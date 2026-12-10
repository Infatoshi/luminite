/* Player.ItemCheck melee swing plus consume/shoot/place/tools/buckets.
 * CatchCritters lives in bug_net.c. UseMiningTools lives in item_tools.c.
 * Consume helpers live in item_consume.c. Dedicated-server netMode 0.
 */

#include "terraria/player/player.h"
#include "terraria/world/game_mode.h"
#include "terraria/world/wiring.h"
#include "terraria/world/dust_update.h"
#include "terraria/world/tile_dust.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/player/fishing.h"
#include "terraria/player/melee_hit.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_worldgen.h"
#include "terraria/world.h"
#include "terraria/world/invasion_start.h"
#include "terraria/world/update_world.h"
#include "world_update_priv.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200,
    TR_PLAYER_FOOD_PARTICLE_SITE = 36403u,
    TR_PLAYER_FOOD_SQUARE_SITE = 36406u,
    TR_PLAYER_FOOD_DIR_SITE = 36408u,
    TR_PLAYER_FOOD_COLOR_SITE = 36409u,
    TR_PLAYER_FOOD_SCALE_SITE = 36410u
};

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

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

static int cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int item_not_same(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.IsNotTheSameAs Item.cs 50709. */
    if (a->net_id == b->net_id && a->stack == b->stack)
        return a->prefix != b->prefix ? 1 : 0;
    return 1;
}

static int ammo_zeros_weapon_damage(int32_t use_ammo)
{
    /* AmmoID.Sets.IsArrow / IsBullet / IsSpecialist (AmmoID.TML.cs 22-32).
     * Unrestored CombineWith zeros Additive and Multiplicative. Player.cs 43742. */
    return tr_player_ammo_kind(use_ammo) >= 0;
}

static int32_t get_weapon_damage(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                 const tr_tick_item_t *it)
{
    /* Player.GetWeaponDamage Player.cs 43708-43761: GetTotalDamage of the
     * item's class applied to item.damage. The ammo-class zeroing is the
     * pre-0083 unrestored-modifier artifact; a client-faithful run (0083)
     * restores the arrow / bullet / specialist modifiers, whose effects
     * (archery, magic quiver, ...) are not stored yet. */
    int32_t v;
    int32_t dc = it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0;

    {
        int32_t kind = tr_player_ammo_kind(it->use_ammo);
        if (tr_item_sets_is_ranged_specialist_weapon(it->type)) {
            if (kind == 0 || kind == 1)
                return 0; /* two ammo modifiers: not reached by vanilla weapons */
            kind = 2;
        }
        v = tr_f32_to_i32(tr_player_total_damage_apply_ammo(sim, p, dc, kind, (float)it->damage,
                                                            0, 0.0f) + 5.0e-6f);
    }
    if (v < 0)
        v = 0;
    if (!sim->client.on
        && (ammo_zeros_weapon_damage(it->use_ammo)
            || tr_item_sets_is_ranged_specialist_weapon(it->type)))
        return 0;
    return v;
}


int32_t tr_player_weapon_damage_of(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    const tr_tick_item_t *it)
{
    return get_weapon_damage(sim, p, it);
}

static float get_weapon_knockback(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  const tr_tick_item_t *it)
{
    /* Player.GetWeaponKnockback Player.cs 43657: Math.Max(0,
     * GetTotalKnockback(item.DamageType).ApplyTo(knockBack)). */
    int32_t dc = it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0;
    float kb = tr_player_total_knockback_apply(sim, p, dc, it->knock_back);
    return kb > 0.0f ? kb : 0.0f;
}

static int apply_item_time(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *it)
{
    /* Player.ApplyItemTime Player.cs 3082. ItemLoader.UseItem is not false. */
    int32_t frames;

    frames = tr_player_total_use_time(sim, p, (float)it->use_time, it);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

static int tile_in_item_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    /* Player.IsTargetTileInItemRange Player.cs 38690. */
    float tx;
    float ty;
    float boost;
    float rx;
    float ry;

    tx = (float)sim->world.player_tile_target_x;
    ty = (float)sim->world.player_tile_target_y;
    boost = (float)it->tile_boost;
    rx = (float)sim->world.player_tile_range_x;
    ry = (float)sim->world.player_tile_range_y;
    if (p->position.x / 16.0f - rx - boost > tx)
        return 0;
    if ((p->position.x + (float)p->width) / 16.0f + rx + boost - 1.0f < tx)
        return 0;
    if (p->position.y / 16.0f - ry - boost > ty)
        return 0;
    if ((p->position.y + (float)p->height) / 16.0f + ry + boost - 2.0f < ty)
        return 0;
    return 1;
}

static void item_icon_cache_update(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                   int32_t type)
{
    /* Main.ItemIconCacheUpdate Main.cs 39872. GamepadDisableCursorItemIcon
     * is false when PlayerInput.UsingGamepad is false. */
    p->cursor_item_icon_enabled = 1;
    sim->world.item_icon_cache_screen_position.x = (float)sim->world.mouse_x;
    sim->world.item_icon_cache_screen_position.y = (float)sim->world.mouse_y;
    sim->world.item_icon_cache_selected_item_id = type;
    sim->world.item_icon_cache_time = 10;
}


static void mouse_world(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                        int32_t *mx, int32_t *my)
{
    /* Main.MouseWorld Main.cs 2703. */
    *mx = (int32_t)((float)sim->world.mouse_x + sim->world.screen_position.x);
    if (p->grav_dir == -1.0f)
        *my = (int32_t)(sim->world.screen_position.y
                        + (float)sim->world.screen_height
                        - (float)sim->world.mouse_y);
    else
        *my = (int32_t)((float)sim->world.mouse_y + sim->world.screen_position.y);
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue Utils.cs 198. */
    float num;
    float v;

    num = to - from;
    if (num == 0.0f)
        return 0.0f;
    v = (t - from) / num;
    if (clamped) {
        if (v < 0.0f)
            v = 0.0f;
        if (v > 1.0f)
            v = 1.0f;
    }
    return v;
}

static int find_buff_index(const tr_tick_player_t *p, int32_t type)
{
    int32_t i;

    /* Player.FindBuffIndex Player.cs:3690. */
    if (type >= 0 && type < (int32_t)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0]))
        && p->buff_immune[type])
        return -1;
    for (i = 0; i < (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])); i++) {
        if (p->buff_time[i] >= 1 && p->buff_type[i] == type)
            return (int)i;
    }
    return -1;
}

#include "particle_tables.inc"

static int food_colors_row(int32_t type)
{
    size_t k;
    for (k = 0; k < sizeof(k_food_colors) / sizeof(k_food_colors[0]); k++)
        if (k_food_colors[k].type == type)
            return (int)k;
    return -1;
}

static int food_particle_colors(int32_t type, int32_t *ncolors)
{
    /* ItemID.Sets.FoodParticleColors ItemID.cs 589. */
    int r = food_colors_row(type);
    if (r < 0)
        return 0;
    *ncolors = k_food_colors[r].n;
    return 1;
}

static int wu_wire_red(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!wu_in_array(w, x, y))
        return 0;
    return (w->state[wu_id(w, x, y)].bits & TR_STATE_WIRE_RED) != 0 ? 1 : 0;
}

static void wu_set_wire_red(tr_world_t *w, int32_t x, int32_t y, int v)
{
    size_t id;

    if (!wu_in_array(w, x, y))
        return;
    id = wu_id(w, x, y);
    if (v)
        w->state[id].bits |= TR_STATE_WIRE_RED;
    else
        w->state[id].bits &= ~TR_STATE_WIRE_RED;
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

static int put_item_from_usage(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t type, int32_t selected)
{
    /* Player.PutItemInInventoryFromItemUsage Player.cs 35127. */
    int32_t i;
    int rc;

    for (i = 0; i < 58; i++) {
        tr_tick_item_t *it = &p->inventory[i];
        if (it->stack > 0 && it->type == type && it->stack < it->max_stack) {
            it->stack++;
            return TR_TICK_OK;
        }
    }
    if (selected >= 0 && (p->inventory[selected].type == 0
                          || p->inventory[selected].stack <= 0)) {
        rc = tr_item_set_defaults(sim,&p->inventory[selected], type);
        if (rc != TR_TICK_OK)
            return tr_tick_sim_fail(sim, rc,
                                    "UNIMPLEMENTED SetDefaults type %d Item.cs:48324",
                                    (int)type);
        /* Item.SetDefaults netMode 0. Item.cs 48335. */
        p->inventory[selected].player_index_the_item_is_reserved_for =
            sim->world.my_player;
        return TR_TICK_OK;
    }
    {
        tr_tick_item_t item2;
        int32_t slot;

        /* Player.cs 35142. GetItemSettings.ItemCreatedFromItemUsage is
         * default(GetItemSettings). PopupText is presentation. */
        memset(&item2, 0, sizeof(item2));
        rc = tr_item_set_defaults(sim,&item2, type);
        if (rc != TR_TICK_OK)
            return tr_tick_sim_fail(sim, rc,
                                    "UNIMPLEMENTED SetDefaults type %d Item.cs:48324",
                                    (int)type);
        rc = tr_player_get_item(sim, p->who_am_i, &item2);
        if (rc != TR_TICK_OK)
            return rc;
        if (item2.stack > 0) {
            rc = tr_item_new_item(sim, (int32_t)p->position.x,
                                  (int32_t)p->position.y, p->width, p->height,
                                  type, 1, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
}

static int counts_as_melee_or_whip(const tr_tick_item_t *it)
{
    /* Item.CountsAsClass Melee or SummonMeleeSpeed. DamageClass.cs 156.
     * Vanilla type ids: Melee 2, MeleeNoSpeed 3, SummonMeleeSpeed 7. */
    int32_t dc;

    if (it->type <= 0)
        return 0;
    dc = tr_item_defaults_damage_class_type_id((uint32_t)it->type);
    return (dc == 2 || dc == 3 || dc == 7) ? 1 : 0;
}

static int can_auto_reuse(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_item_t *it, int *out)
{
    /* Player.CanAutoReuseItem Player.cs 43267. */
    *out = 0;
    if (it->auto_reuse) {
        *out = 1;
        return TR_TICK_OK;
    }
    if (p->auto_reuse_glove) {
        /* CombinedHooks.CanAutoReuseItem is null for vanilla. Player.cs 43276. */
        if (counts_as_melee_or_whip(it))
            *out = 1;
    }
    if (p->auto_reuse_all_weapons && it->damage > 0
        && (!it->channel || !p->channel))
        *out = 1;
    (void)sim;
    return TR_TICK_OK;
}

static int check_can_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. */
    return tr_player_item_check_can_use(sim, p, it, out);
}

static void held_rotate(float *x, float *y, float radians)
{
    /* Utils.RotatedBy about the origin. */
    float c = (float)cos((double)radians), sn = (float)sin((double)radians);
    float nx = *x * c - *y * sn;
    float ny = *x * sn + *y * c;
    *x = nx;
    *y = ny;
}

int tr_player_mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *p, float *x, float *y)
{
    /* Player.MountedCenter Player.cs 2304-2306 with HeightOffsetHitboxCenter
     * 2239-2248. */
    float h = 0.0f;

    if (p->mount.active) {
        if (!tr_mount_supported(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED MountedCenter mount type %d Player.cs:2241",
                                    (int)p->mount.type);
        h = (float)tr_mount_player_offset_hitbox(p);
    } else if (p->portable_stool_info.is_in_use) {
        h = (float)(p->portable_stool_info.height_boost - p->portable_stool_info.visual_y_offset);
    }
    *x = p->position.x + (float)(p->width / 2);
    *y = p->position.y + 21.0f + h;
    return TR_TICK_OK;
}

int tr_player_rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *p, float *px,
                                     float *py, int add_gfx_off_y)
{
    /* Player.RotatedRelativePoint(pos, reverseRotation: false, addGfxOffY)
     * Player.cs:2941-2965. */
    float num = p->full_rotation;
    float vx = p->position.x + (float)(p->width / 2);
    float vy = p->position.y + (float)p->height + p->gfx_off_y;
    int32_t num2;
    float v2x = 0.0f, v2y, rx = 0.0f, ry, dx, dy;
    float dirx, diry;

    if (p->sleeping.is_sleeping)
        num = 0.0f;
    if (p->mount.active && !tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RotatedRelativePoint mount type %d Player.cs:2948",
                                (int)p->mount.type);
    num2 = tr_mount_player_offset(p) / 2 + 4;
    v2y = (float)(-num2);
    ry = (float)num2;
    held_rotate(&rx, &ry, num);
    v2x += rx;
    v2y += ry;
    if (add_gfx_off_y)
        *py += p->gfx_off_y;
    dx = *px - vx;
    dy = *py - vy;
    held_rotate(&dx, &dy, num);
    *px = vx + dx + v2x;
    *py = vy + dy + v2y;
    dirx = (float)p->direction;
    diry = p->grav_dir;
    if (p->sleeping.is_sleeping) {
        /* GetSleepingOffsetInfo PlayerSleepingHelper.cs 27-33. */
        *px += p->sleeping.visual_offset_of_bed_base.x * dirx;
        *py += p->sleeping.visual_offset_of_bed_base.y * diry
            + (float)p->sleeping.sleeping_index * p->grav_dir * -4.0f;
    }
    if (p->sitting.is_sitting) {
        /* GetSittingOffsetInfo PlayerSittingHelper.cs 16-28. */
        float seat = -4.0f + (float)(int32_t)p->sitting.offset_for_seat.y;
        *px += (float)(p->sitting.sitting_index * p->direction * 8)
            + p->sitting.offset_for_seat.x * dirx;
        *py += (float)p->sitting.sitting_index * p->grav_dir * -4.0f
            + p->sitting.offset_for_seat.y * p->grav_dir + seat;
    }
    return TR_TICK_OK;
}

static int held_rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                       float *px, float *py)
{
    /* Player.RotatedRelativePoint(pos) Player.cs:2941-2965 (addGfxOffY). */
    return tr_player_rotated_relative_point(sim, p, px, py, 1);
}

int32_t tr_player_biome_torch_hold_style(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                         int32_t style)
{
    /* Player.BiomeTorchHoldStyle Player.cs:33238 (UsingBiomeTorches is
     * unlockedBiomeTorches && builderAccStatus[11] == 0). */
    int32_t num2 = style;
    if (p->unlocked_biome_torches && p->builder_acc_status[11] == 0 && num2 == 8) {
        /* Player.BiomeTorchHoldStyle Player.cs:33242; zone bits as in
         * item_place.c biome_torch_place_style. SceneEffect is -1. */
#define ZB(b, n) (((b).value & (uint8_t)(1u << (n))) != 0)
        int32_t underworld = sim->world.max_tiles_y - 200;
        if (ZB(p->zone5, 0))
            num2 = 5353;
        else if (ZB(p->zone4, 5))
            num2 = 4388;
        else if (ZB(p->zone1, 0))
            num2 = 3004;
        else if (p->position.y > (float)(underworld * 16))
            num2 = 433;
        else if (ZB(p->zone1, 2))
            num2 = 4387;
        else if (ZB(p->zone1, 1))
            num2 = 4385;
        else if (ZB(p->zone1, 6))
            num2 = 4386;
        else if (ZB(p->zone1, 5))
            num2 = 974;
        else if (ZB(p->zone2, 6))
            num2 = 5293;
        else if (ZB(p->zone1, 4))
            num2 = 4388;
        else if ((ZB(p->zone2, 5) && (double)p->position.y < sim->world.world_surface * 16.0)
                 || ZB(p->zone2, 7))
            num2 = 4383;
        else if (ZB(p->zone2, 5) && sim->world.remix_world)
            num2 = 4383;
#undef ZB
    }
    return num2;
}

static int held_torch_light(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    /* ItemCheck_EmitHeldItemLight Player.cs 41168-41258 (torches): the dust
     * (on screen under the 0083 client frame) and the held light. */
    static const int32_t k_torch_dust[24] = {
        6, 59, 60, 61, 62, 63, 64, 65, 75, 135, 158, 169, 156, 234, 66, 242, 293,
        294, 295, 296, 297, 298, 307, 310
    };
    int32_t max_value;
    int32_t draw;
    int32_t num2 = it->type;
    int32_t num = 0;
    int32_t num3;
    float lr, lg, lb, lx, ly;
    tr_tick_vec2_t pos;
    int rc;

    num2 = tr_player_biome_torch_hold_style(sim, p, num2);
    /* Player.cs 41171: Torches[type] && !wet, or WaterTorches[BiomeTorchHoldStyle(type)]. */
    if (!((tr_item_sets_torches(it->type) && !p->wet) || tr_item_sets_water_torches(num2)))
        return TR_TICK_OK;
    if (p->pulley || p->happy_fun_torch_time)
        return TR_TICK_OK;
    switch (num2) {
    case 523: num = 8; break;
    case 974: num = 9; break;
    case 1245: num = 10; break;
    case 1333: num = 11; break;
    case 2274: num = 12; break;
    case 3004: num = 13; break;
    case 3045: num = 14; break;
    case 3114: num = 15; break;
    case 4383: num = 16; break;
    case 4384: num = 17; break;
    case 4385: num = 18; break;
    case 4386: num = 19; break;
    case 4387: num = 20; break;
    case 4388: num = 21; break;
    case 5293: num = 22; break;
    case 5353: num = 23; break;
    default:
        if (num2 >= 427)
            num = num2 - 426;
        break;
    }
    if (num < 0)
        num = 0;
    if (num > 23)
        num = 23;
    tr_light_torch_color(sim, num, &lr, &lg, &lb);
    num3 = k_torch_dust[num];
    max_value = 30;
    if (p->item_animation > 0)
        max_value = 7;
    draw = tr_rng_next_max(&sim->main_rand, max_value, 41225u);
    if (draw == 0) {
        /* Player.cs 41226-41236 / 41243-41253: NewDust (Main.dust[6000] when
         * culled), noGravity on Next(3) != 0, velocity, RotatedRelativePoint. */
        int32_t dslot = 6000;
        float dx, dy, vx, vy;
        if (p->direction == -1) {
            pos.x = p->item_location.x - 16.0f;
            pos.y = p->item_location.y - 14.0f * p->grav_dir;
        } else {
            pos.x = p->item_location.x + 6.0f;
            pos.y = p->item_location.y - 14.0f * p->grav_dir;
        }
        rc = tr_npc_dust_new(sim, pos.x, pos.y, 4, 4, num3, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &dslot);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 41227u) != 0)
            TR_TRY(tr_npc_dust_set_bool(sim, dslot, "noGravity", 1));
        rc = tr_npc_dust_get_vec2(sim, dslot, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 0.3f;
        vy *= 0.3f;
        vy -= 1.5f;
        TR_TRY(tr_npc_dust_set_vec2(sim, dslot, "velocity", vx, vy));
        rc = tr_npc_dust_get_vec2(sim, dslot, "position", &dx, &dy);
        if (rc != TR_TICK_OK)
            return rc;
        rc = held_rotated_relative_point(sim, p, &dx, &dy);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_vec2(sim, dslot, "position", dx, dy));
        if (num3 == 66) {
            TR_TRY(tr_npc_dust_set_color(sim, dslot, "color", (uint8_t)sim->world.disco_r,
                                        (uint8_t)sim->world.disco_g, (uint8_t)sim->world.disco_b, 255));
            TR_TRY(tr_npc_dust_set_bool(sim, dslot, "noGravity", 1));
        }
    }
    /* Player.cs 41239 / 41256: the held torch light (only the client frame
     * keeps a light map). */
    if (!sim->client.on)
        return TR_TICK_OK;
    if (p->direction == -1) {
        lx = p->item_location.x - 12.0f + p->velocity.x;
        ly = p->item_location.y - 14.0f + p->velocity.y;
    } else {
        lx = p->item_location.x + 12.0f + p->velocity.x;
        ly = p->item_location.y - 14.0f + p->velocity.y;
    }
    rc = held_rotated_relative_point(sim, p, &lx, &ly);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_light_add_pos(sim, lx, ly, lr, lg, lb);
}

static int held_light(tr_tick_sim_t *sim, tr_tick_player_t *p, float lx, float ly, float r,
                      float g, float b)
{
    /* Lighting.AddLight(RotatedRelativePoint(pos), r, g, b); only the client
     * frame keeps a light map. */
    int rc;
    if (!sim->client.on)
        return TR_TICK_OK;
    rc = held_rotated_relative_point(sim, p, &lx, &ly);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_light_add_pos(sim, lx, ly, r, g, b);
}

static int held_candle(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t base, float dleft,
                       float dright, int32_t dtype, float r, float g, float b, uint32_t site)
{
    /* The candle-style arms of ItemCheck_EmitHeldItemLight (Player.cs
     * 41260-41356): Next(base or 7) dust above the hand, then the light at
     * itemLocation.X - 16 / + 6 + velocity.X, itemLocation.Y - 14. */
    int32_t max_value = p->item_animation > 0 ? 7 : base;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, max_value, site) == 0) {
        int32_t ds = 6000;
        float dx = p->item_location.x + (p->direction == -1 ? dleft : dright);
        float dy = p->item_location.y - 20.0f * p->grav_dir;
        float vx, vy, px, py;
        rc = tr_npc_dust_new(sim, dx, dy, 4, 4, dtype, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, site + 1u) != 0)
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 0.3f;
        vy *= 0.3f;
        vy -= 1.5f;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
        rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc != TR_TICK_OK)
            return rc;
        rc = held_rotated_relative_point(sim, p, &px, &py);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
    }
    return held_light(sim, p,
                      p->item_location.x + (p->direction == -1 ? -16.0f : 6.0f) + p->velocity.x,
                      p->item_location.y - 14.0f, r, g, b);
}

static int held_simple_light(tr_tick_sim_t *sim, tr_tick_player_t *p, float r, float g,
                             float b)
{
    return held_light(sim, p,
                      p->item_location.x + (p->direction == -1 ? -16.0f : 6.0f) + p->velocity.x,
                      p->item_location.y - 14.0f, r, g, b);
}

static int hand_position(tr_tick_sim_t *sim, const tr_tick_player_t *p, float *hx, float *hy,
                         int *has)
{
    /* Player.HandPosition Player.cs:2897-2915. The only mount hand
     * delegate is mount 52's NoHandPosition (Mount.cs 1977,
     * DelegateMethods.cs 117): no value. Others use MountedCenter. */
    int32_t idx = p->body_frame.y / 56;
    float vx, vy;
    *has = 0;
    if (p->mount.active && p->mount.type == 52)
        return TR_TICK_OK;
    *has = 1;
    if (idx < 0 || idx >= 20)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HandPosition OffsetsPlayerOnhand[%d] Player.cs:2905",
                                (int)idx);
    vx = sim->world.offsets_player_onhand[idx].x * 2.0f;
    vy = sim->world.offsets_player_onhand[idx].y * 2.0f;
    if (p->direction != 1)
        vx = (float)p->body_frame.w - vx;
    if (p->grav_dir != 1.0f)
        vy = (float)p->body_frame.h - vy;
    vx -= (float)(p->body_frame.w - p->width) / 2.0f;
    vy -= (float)(p->body_frame.h - 42) / 2.0f;
    vx += -20.0f / 2.0f;
    vy += -42.0f / 2.0f;
    {
        float mx, my;
        int rc = tr_player_mounted_center(sim, p, &mx, &my);

        if (rc != TR_TICK_OK)
            return rc;
        *hx = mx + vx;
        *hy = my + vy;
    }
    return held_rotated_relative_point(sim, p, hx, hy);
}

static int emit_held_item_light(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it)
{
    /* Player.ItemCheck_EmitHeldItemLight Player.cs:41168-41437. */
    int32_t t = it->type;
    int rc = held_torch_light(sim, p, it);

    if (rc != TR_TICK_OK)
        return rc;
    if ((t == 105 || t == 713) && !p->wet && !p->pulley) {
        rc = held_candle(sim, p, 20, -12.0f, 4.0f, 6, 1.0f, 0.95f, 0.8f, 41264u);
    } else if (t == 148 && !p->wet && !p->pulley) {
        rc = held_candle(sim, p, 10, -12.0f, 4.0f, 172, 0.0f, 0.5f, 1.0f, 41294u);
    } else if (t == 3117 && !p->wet && !p->pulley) {
        p->item_location.x -= (float)(p->direction * 4);
        rc = held_candle(sim, p, 10, -10.0f, 6.0f, 242, 0.9f, 0.1f, 0.75f, 41330u);
    } else if (t == 5322 && !p->wet && !p->pulley) {
        rc = held_simple_light(sim, p, 0.2f, 0.3f, 0.32f);
    }
    if (rc != TR_TICK_OK)
        return rc;
    if (t == 282 && !p->pulley)
        rc = held_simple_light(sim, p, 0.7f, 1.0f, 0.8f);
    else if (t == 3002 && !p->pulley) {
        rc = held_simple_light(sim, p, 1.05f, 0.95f, 0.55f);
        if (rc == TR_TICK_OK) {
            p->spelunker_timer++;
            if (p->spelunker_timer >= 10) {
                /* Player.cs 41385-41389. base.Center is the hitbox center
                 * (Player.cs 1057). */
                p->spelunker_timer = 0;
                rc = tr_projectile_spelunker_helper_add_spot(
                    sim, p->position.x + (float)(p->width / 2),
                    p->position.y + (float)(p->height / 2));
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    } else if (t == 286 && !p->pulley)
        rc = held_simple_light(sim, p, 0.7f, 0.8f, 1.0f);
    else if (t == 3112 && !p->pulley)
        rc = held_simple_light(sim, p, 1.0f, 0.6f, 0.85f);
    else if (t == 4776 && !p->pulley && sim->client.on) {
        /* Player.cs 41400-41411: spread light from the hand tile, then the
         * hand light. Only the client frame keeps a light map. */
        float lx = p->item_location.x + (p->direction == -1 ? -16.0f : 6.0f) + p->velocity.x;
        float ly = p->item_location.y - 14.0f;

        rc = held_rotated_relative_point(sim, p, &lx, &ly);
        if (rc == TR_TICK_OK)
            rc = tr_light_plot_spread_open(sim, (int32_t)lx >> 4, (int32_t)ly >> 4,
                                           0.9f, 0.35f, 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_light_add_pos(sim, lx, ly, 0.9f, 0.35f, 1.0f);
    }
    if (rc != TR_TICK_OK)
        return rc;
    if (t == 3542) {
        /* Nebula Arcanum Player.cs:41412-41428. */
        float hx, hy, vx, vy;
        int32_t k;
        int has = 0;
        rc = hand_position(sim, p, &hx, &hy, &has);
        if (rc != TR_TICK_OK)
            return rc;
        if (!has)
            goto no_hand_3542;
        vx = hx - p->velocity.x;
        vy = hy - p->velocity.y;
        for (k = 0; k < 4; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, p->position.x + (float)(p->width / 2),
                                 p->position.y + (float)(p->height / 2), 0, 0, 242,
                                 (float)(p->direction * 2), 0.0f, 150, 0, 0, 0, 0, 1.3f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", vx, vy));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f));
            TR_TRY(tr_npc_dust_add_velocity(sim, ds, p->velocity.x, p->velocity.y));
            if (tr_rng_next_max(&sim->main_rand, 2, 41422u) == 0) {
                float rx = 8.0f * (float)tr_rng_next_double(&sim->main_rand, 41423u) + -4.0f;
                float ry = 8.0f * (float)tr_rng_next_double(&sim->main_rand, 41423u) + -4.0f;
                TR_TRY(tr_npc_dust_add_position(sim, ds, rx, ry));
                TR_TRY(tr_npc_dust_scale_plus(sim, ds,
                                             (float)tr_rng_next_double(&sim->main_rand, 41424u)));
                if (tr_rng_next_max(&sim->main_rand, 2, 41425u) == 0)
                    tr_world_dust_custom_set_player(sim, ds, p->who_am_i); /* customData = this */
            }
        }
    }
no_hand_3542:
    if (t != 4952 || p->pulley || p->is_petting_animal)
        return TR_TICK_OK;
    {
        /* Nightglow Player.cs:41430-41445. */
        float px = p->item_location.x + (float)(8 * p->direction);
        float py = p->item_location.y + -10.0f * p->grav_dir;
        rc = held_rotated_relative_point(sim, p, &px, &py);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->client.on) {
            rc = tr_light_add_pos(sim, px, py, 1.0f * 1.3f, 0.7f * 1.3f, 0.8f * 1.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 40, 41443u) == 0) {
            float ang = 0.0f + 6.2831855f * (float)tr_rng_next_double(&sim->main_rand, 41444u);
            float ux = (float)cos((double)ang);
            float uy = (float)sin((double)ang);
            float f = (float)tr_rng_next_double(&sim->main_rand, 41444u);
            float v3x = ux * 4.0f * f;
            float v3y = uy * 4.0f * f;
            int32_t ds = 6000;
            float dpx = px + v3x;
            float dpy = py + v3y;
            rc = tr_npc_dust_new(sim, dpx, dpy, 0, 0, 43, 0.0f, 0.0f, 254, 255, 255, 0, 255,
                                 0.3f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", dpx, dpy));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f));
            if (v3x != 0.0f || v3y != 0.0f) {
                float dx = dpx - px;
                float dy = dpy - py;
                float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", dx * inv * 0.2f, dy * inv * 0.2f));
            }
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.3f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
            tr_world_dust_custom_set_player(sim, ds, p->who_am_i); /* customData = this */
        }
    }
    return TR_TICK_OK;
}

static int start_actual_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t i;
    int32_t frames;
    float multiplier;

    /* Player.ItemCheck_StartActualUse Player.cs 42426. */
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        p->tool_time = 1;
    if (p->grappling[0] > -1) {
        p->pulley = 0;
        p->pulley_dir = 1;
    }
    if (p->grappling[0] > -1
        || tr_item_defaults_use_turn_on_animation_start((uint32_t)it->type)) {
        if (p->control_right)
            p->direction = 1;
        else if (p->control_left)
            p->direction = -1;
    }
    /* StartChanneling Player.cs 43325. */
    if (it->channel) {
        p->channel = 1;
        p->channel_shot_cache.projectile_type_expected = it->shoot;
    }
    p->attack_cd = 0;
    /* ResetMeleeHitCooldowns Player.cs 36795. */
    if (sim->world.my_player == p->who_am_i) {
        for (i = 0; i < TR_NPC_SLOTS; i++)
            p->melee_npc_hit_cooldown[i] = 0;
    }
    /* ApplyItemAnimation Player.cs 3109 / 3140. */
    if (it->create_tile >= 0)
        multiplier = p->tile_speed;
    else if (it->create_wall >= 0)
        multiplier = p->wall_speed;
    else
        multiplier = 1.0f;
    frames = tr_player_total_animation_time(sim, p, (float)it->use_animation * multiplier, it);
    p->item_animation = frames;
    p->item_animation_max = frames;
    /* Player.cs 3146: reuseDelay / TotalUseSpeedMultiplier. */
    p->reuse_delay = tr_f32_to_i32((float)it->reuse_delay
                                   / tr_player_total_use_speed_multiplier(sim, p, it));
    sim->player_item_uses_this_animation[p->who_am_i] = 0; /* Player.cs 3147. */
    /* UseSound PlaySound is culled under Main.dedServ SoundEngine.cs 87. */
    (void)tr_item_sets_skips_initial_use_sound;
    return TR_TICK_OK;
}

float tr_player_adjusted_item_scale(const tr_tick_player_t *p, const tr_tick_item_t *it)
{
    /* Player.GetAdjustedItemScale Player.cs 35517; ApplyMeleeScale 35527
     * only for item.melee. */
    if (tr_player_item_counts_as_melee(it) && p->melee_scale_glove)
        return it->scale * 1.1f;
    return it->scale;
}

static int get_melee_hitbox(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *it, int32_t frame_w, int32_t frame_h,
                            int *dont_attack,
                            int32_t *rx, int32_t *ry, int32_t *rw, int32_t *rh)
{
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    float scale;
    int rc;

    /* ItemCheck_GetMeleeHitbox Player.cs 37609. */
    *dont_attack = 0;
    x = tr_f32_to_i32(p->item_location.x);
    y = tr_f32_to_i32(p->item_location.y);
    w = 32;
    h = 32;
    if (!sim->world.ded_serv) {
        /* heldItemFrame size Player.cs 37613-37635. */
        w = frame_w;
        h = frame_h;
        switch (it->type) {
        case 5094: case 5095: w -= 10; h -= 10; break;
        case 5096: w -= 12; h -= 12; break;
        case 5097: w -= 8; h -= 8; break;
        default: break;
        }
    }
    scale = tr_player_adjusted_item_scale(p, it);
    w = tr_f32_to_i32((float)w * scale);
    h = tr_f32_to_i32((float)h * scale);
    if (p->direction == -1)
        x -= w;
    if (p->grav_dir == 1.0f)
        y -= h;
    if (it->use_style == 1) {
        if ((double)p->item_animation
            < (double)p->item_animation_max * 0.333) {
            if (p->direction == -1)
                x -= tr_f64_to_i32((double)w * 1.4 - (double)w);
            w = tr_f64_to_i32((double)w * 1.4);
            y += tr_f64_to_i32((double)h * 0.5 * (double)p->grav_dir);
            h = tr_f64_to_i32((double)h * 1.1);
        } else if (!((double)p->item_animation
                     < (double)p->item_animation_max * 0.666)) {
            if (p->direction == 1)
                x -= tr_f64_to_i32((double)w * 1.2);
            w *= 2;
            y -= tr_f64_to_i32(((double)h * 1.4 - (double)h)
                               * (double)p->grav_dir);
            h = tr_f64_to_i32((double)h * 1.4);
        }
    } else if (it->use_style == 3) {
        rc = tr_player_melee_use_style_3_hitbox(sim, p, it, dont_attack,
                                                &x, &y, &w, &h);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 1450 && tr_rng_next_max(&sim->main_rand, 3, 37687u) == 0) {
        /* Bubble Wand bubbles, Player.cs 37687-37704. Each Gore.NewGore
         * scale draw runs before the call; slot 600 is the shared dummy. */
        int32_t num3 = -1;
        int32_t gt = 0;
        float gx = (float)(x + tr_rng_next_max(&sim->main_rand, w, 37689u));
        float gy = (float)(y + tr_rng_next_max(&sim->main_rand, h, 37690u));

        if (tr_rng_next_max(&sim->main_rand, 500, 37691u) == 0)
            gt = 415;
        else if (tr_rng_next_max(&sim->main_rand, 250, 37693u) == 0)
            gt = 414;
        else if (tr_rng_next_max(&sim->main_rand, 80, 37695u) == 0)
            gt = 413;
        else if (tr_rng_next_max(&sim->main_rand, 10, 37697u) == 0)
            gt = 412;
        else if (tr_rng_next_max(&sim->main_rand, 3, 37699u) == 0)
            gt = 411;
        if (gt != 0) {
            float gs = (float)tr_rng_next_range(&sim->main_rand, 51, 101, 37692u) * 0.01f;

            rc = tr_npc_gore_new(sim, gx, gy, 0.0f, 0.0f, gt, gs, &num3);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (num3 >= 0) {
            float vx;
            float vy;

            rc = tr_npc_gore_get_vec2(sim, num3, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, num3, "velocity",
                                          vx + (float)(p->direction * 2), vy * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (it->type == 3542)
        *dont_attack = 1;
    if (it->type == 3779) {
        /* Player.cs 37711-37723. */
        float vx = p->item_location.x + (float)(p->direction * 30);
        float vy = p->item_location.y + -8.0f;
        float v2x = vx - p->position.x;
        float v2y = vy - p->position.y;
        float num4;

        *dont_attack = 1;
        for (num4 = 0.0f; num4 < 1.0f; num4 += 0.2f) {
            float ax = p->old_position.x + v2x + 0.0f;
            float ay = p->old_position.y + v2y + p->gfx_off_y;
            float v3x = ax + (vx - ax) * num4;
            float v3y = ay + (vy - ay) * num4;
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, vx - 8.0f, vy - 8.0f, 16, 16, 27, 0.0f, -2.0f, 0,
                                 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", v3x, v3y);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f,
                                          (0.0f - p->grav_dir) * 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    *rx = x;
    *ry = y;
    *rw = w;
    *rh = h;
    return TR_TICK_OK;
}

static int cut_ignore_tile(const tr_tick_player_t *p, const tr_tick_item_t *it,
                           int32_t type)
{
    /* ItemCheck_GetTileCutIgnoreList Player.cs 37192 / GetTileCutIgnorance 37202. */
    int allow_regrowth;

    allow_regrowth = (it->type == 213 || it->type == 5295) ? 1 : 0;
    if (allow_regrowth)
        return tr_tile_sets_tile_cut_ignore_regrowth(type);
    if (p->dont_hurt_nature)
        return tr_tile_sets_tile_cut_ignore_ignore_dont_hurt_nature(type);
    return tr_tile_sets_tile_cut_ignore_none(type);
}

static int can_cut_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t below;
    uint16_t t;

    /* WorldGen.CanCutTile WorldGen.cs 65105. */
    w = &sim->ck->world;
    if (!wu_in_array(w, x, y + 1))
        return 0;
    below = wu_type(w, x, y + 1);
    if (below == 78 || below == 380 || below == 579)
        return 0;
    t = wu_type(w, x, y);
    if (t == 254)
        return wu_frame_x(w, x, y) >= 144 ? 1 : 0;
    return 1;
}

static int cut_tiles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                     const tr_tick_item_t *it,
                     int32_t rx, int32_t ry, int32_t rw, int32_t rh)
{
    int32_t min_x;
    int32_t max_x;
    int32_t min_y;
    int32_t max_y;
    int32_t i;
    int32_t j;
    uint16_t type;
    int active;
    const tr_world_t *w;
    int rc;

    /* ItemCheck_CutTiles Player.cs 37214. */
    min_x = rx / 16;
    max_x = (rx + rw) / 16 + 1;
    min_y = ry / 16;
    max_y = (ry + rh) / 16 + 1;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (min_x < 0)
        min_x = 0;
    if (min_y < 0)
        min_y = 0;
    if (max_x > w->width)
        max_x = w->width;
    if (max_y > w->height)
        max_y = w->height;
    for (i = min_x; i < max_x; i++) {
        for (j = min_y; j < max_y; j++) {
            if (!wu_in_array(w, i, j))
                continue;
            type = wu_type(w, i, j);
            active = wu_active(w, i, j);
            if (!active)
                continue;
            if (!tr_tile_sets_main_tile_cut((int32_t)type))
                continue;
            if (cut_ignore_tile(p, it, (int32_t)type))
                continue;
            if (!can_cut_tile(sim, i, j))
                continue;
            if (it->type == 1786) {
                uint16_t saved;
                int32_t hay;
                int32_t slot;

                /* ItemCheck_CutTiles sickle Player.cs 37226. */
                saved = type;
                rc = tr_tick_kill_tile(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
                if (wu_active(w, i, j))
                    continue;
                hay = 0;
                switch (saved) {
                case 3:
                case 24:
                case 61:
                case 110:
                case 201:
                case 529:
                case 637:
                    hay = tr_rng_next_range(&sim->main_rand, 1, 3, 37239u);
                    break;
                case 73:
                case 74:
                case 113:
                    hay = tr_rng_next_range(&sim->main_rand, 2, 5, 37244u);
                    break;
                default:
                    break;
                }
                if (hay > 0) {
                    rc = tr_item_new_item(sim, i * 16, j * 16, 16, 16, 1727,
                                          hay, 0, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                continue;
            }
            rc = tr_tick_kill_tile(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

int tr_player_item_cut_tiles(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                             const tr_tick_item_t *it, int32_t rx, int32_t ry,
                             int32_t rw, int32_t rh)
{
    return cut_tiles(sim, p, it, rx, ry, rw, rh);
}

static int player_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              const tr_tick_npc_t *n)
{
    tr_collision_query_t cq;
    float pcx;
    float pcy;
    float ncx;
    float ncy;
    int hit;

    /* Player.CanHit Player.cs 35486. */
    if (!sim->ck)
        return 1;
    tr_collision_query_init(&cq, &sim->ck->world);
    hit = tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width,
                               p->height, n->position.x, n->position.y,
                               n->width, n->height);
    if (hit)
        return 1;
    pcx = p->position.x + (float)p->width * 0.5f
        + (float)(p->direction * p->width / 2);
    pcy = p->position.y + (float)p->height * 0.5f
        + p->grav_dir * (float)(-p->height) / 3.0f;
    ncx = n->position.x + (float)n->width * 0.5f;
    ncy = n->position.y + (float)n->height * 0.5f - (float)(n->height / 3);
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    ncy = n->position.y + (float)n->height * 0.5f;
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    pcy = p->position.y + (float)p->height * 0.5f;
    ncy = n->position.y + (float)n->height * 0.5f + (float)(n->height / 3);
    if (tr_collision_can_hit_line(&cq, pcx, pcy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    return 0;
}

static int process_hit_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_item_t *it, int32_t rx, int32_t ry,
                           int32_t rw, int32_t rh, int32_t original_damage,
                           float knock_back, int32_t npc_index)
{
    tr_tick_npc_t *n;
    int32_t nx;
    int32_t ny;
    int flag;
    int flag3;
    int32_t weapon_crit;
    int32_t banner;
    float source;
    int32_t varied;
    float damage;
    float scaling_bonus;
    tr_npc_hit_info_t hit;
    int32_t dmg_done;
    int rc;
    int32_t cd;

    n = &sim->npcs[npc_index];
    /* ProcessHitAgainstNPC Player.cs 36840. */
    if (n->dont_take_damage || (p->dont_hurt_critters
                                && tr_npc_sets_counts_as_critter(n->type))) {
        /* ZappingJellyfish TakeDamageFromJellyfish stays closed. */
        return TR_TICK_OK;
    }
    if (n->friendly)
        return TR_TICK_OK;
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    flag = (rx < nx + n->width && rx + rw > nx && ry < ny + n->height
            && ry + rh > ny) ? 1 : 0;
    if (it->type == 121) {
        rc = tr_player_melee_volcano_hit_flag(sim, p, it, rx, ry, rw, rh, n,
                                              &flag);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag)
        return TR_TICK_OK;
    if (!n->no_tile_collide && !player_can_hit_npc(sim, p, n))
        return TR_TICK_OK;
    /* GetIncomingStrikeModifiers + standard crit Player.cs 36881. */
    flag3 = 0;
    weapon_crit = tr_player_weapon_crit(sim, p, it);
    if (tr_rng_next_range(&sim->main_rand, 1, 101, 36891u) <= weapon_crit)
        flag3 = 1;
    scaling_bonus = 0.0f;
    rc = tr_player_melee_apply_parry(sim, p, it, &scaling_bonus);
    if (rc != TR_TICK_OK)
        return rc;
    {
        float special_mul = 1.0f;

        /* Player.cs 36909. num starts 1000; SourceDamage *= num/1000. */
        if (it->type == 426 && (float)n->life >= (float)n->life_max * 0.9f)
            special_mul = 2.5f;
        if (it->type == 5096) {
            int32_t num3 = 0;

            if (find_buff_index(p, 26) != -1)
                num3 = 1;
            if (find_buff_index(p, 206) != -1)
                num3 = 2;
            if (find_buff_index(p, 207) != -1)
                num3 = 3;
            special_mul = 1.0f + 0.05f * (float)num3;
        }
        if (it->type == 671) {
            float t;
            float lerp;

            t = (float)n->life / (float)n->life_max;
            lerp = get_lerp_value(1.0f, 0.1f, t, 1);
            special_mul = 1.0f + lerp;
            /* ParticleOrchestrator is net presentation Player.cs 36934. */
        }
        /* 3258 Slap Hand ParticleOrchestra is presentation Player.cs 36950. */
        if (it->type == 5129
            && (n->town_npc || tr_npc_sets_acts_like_town_npc(n->type))
            && n->type == 18)
            special_mul *= 2.0f;
        source = (float)original_damage;
        if (source < 1.0f)
            source = 1.0f;
        source = source * special_mul;
    }
    /* 5382 ParticleOrchestra is presentation Player.cs 36957. */
    rc = tr_player_melee_status_to_npc(sim, p, it->type, npc_index);
    if (rc != TR_TICK_OK)
        return rc;
    if (n->life > 5) {
        rc = tr_player_melee_on_hit(sim, p,
                                    n->position.x + (float)n->width * 0.5f,
                                    n->position.y + (float)n->height * 0.5f, n);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* ToHitInfo GetDamage NPC.TML.Hit.cs 203. ScalingBonusDamage is
     * applied before DamageVar. Player.cs 36904 / Hit.cs 214. */
    if (source < 1.0f)
        source = 1.0f;
    {
        /* GetIncomingStrikeModifiers NPC.cs:65620-65631: Defense.Base,
         * FlatBonusDamage for negative defense, ichor / Betsy's Curse
         * Defense.Flat. GetDamage NPC.TML.Hit.cs:213-226. */
        float flat_bonus = n->defense < 0 ? (float)(-n->defense) : 0.0f;
        float def = n->defense >= 0 ? (float)n->defense : 0.0f;
        float def_flat = 0.0f;
        float pen;

        if (n->ichor)
            def_flat -= 15.0f;
        if (n->betsys_curse)
            def_flat -= 40.0f;
        damage = source;
        damage += flat_bonus + scaling_bonus * damage;
        /* ApplyBannerOffenseBuff Player.cs:36901 -> TargetDamageMultiplier
         * (NPC.TML.Hit.cs:215). */
        damage *= tr_player_banner_offense_mul(sim, n);
        /* Main.DamageVar(damage, 15, luck): ToHitInfo passes Player.luck
         * (Player.cs 36981, NPC.TML.Hit.cs 219). */
        /* SuperArmor skips GetDamage's DamageVar draw (NPC.TML.Hit.cs 205). */
        if (n->defense < 9999) {
            varied = tr_main_damage_var(sim, damage, p->luck, 57327u);
            damage = (float)varied;
        }
        def += def_flat;
        if (def < 0.0f)
            def = 0.0f;
        /* ArmorPenetration += GetWeaponArmorPenetration(sItem); 5129 on a
         * town NPC adds ScalingArmorPenetration 1 (Player.cs 36943-36979). */
        pen = (float)tr_player_weapon_armor_pen(sim, p, it);
        if (it->type == 5129
            && (n->town_npc || tr_npc_sets_acts_like_town_npc(n->type)))
            pen += def;
        def -= pen;
        if (def < 0.0f)
            def = 0.0f;
        damage = damage - def * 0.5f;
    }
    if (damage < 1.0f)
        damage = 1.0f;
    if (flag3)
        damage *= 2.0f;
    /* GetIncomingStrikeModifiers: FinalDamage *= takenDamageMultiplier.
     * NPC.cs 65618 (critters lane; the Selenian takes 3x while rolling). */
    damage *= n->taken_damage_multiplier;
    varied = tr_f32_to_i32(damage);
    if (varied < 1)
        varied = 1;
    if (n->defense >= 9999) /* SuperArmor: 1, or 2 on a crit (NPC.TML.Hit.cs 205-211). */
        varied = flag3 ? 2 : 1;
    memset(&hit, 0, sizeof(hit));
    hit.source_damage = tr_f32_to_i32(source);
    if (hit.source_damage < 1)
        hit.source_damage = 1;
    hit.damage = varied;
    hit.crit = flag3;
    hit.knockback = knock_back * n->knock_back_resist;
    hit.hit_direction = p->direction;
    rc = tr_npc_strike_npc_hit(sim, npc_index, &hit, 0, 0, &dmg_done);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_melee_apply_npc_on_hit_effects(sim, p, it, rx, ry, rw, rh,
                                                  hit.source_damage, hit.knockback,
                                                  npc_index, hit.source_damage,
                                                  dmg_done);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_melee_npc_to_banner(sim, n, &banner);
    if (rc != TR_TICK_OK)
        return rc;
    if (banner >= 0)
        p->last_creature_hit = banner;
    rc = tr_player_melee_add_dps(sim, p, n, dmg_done);
    if (rc != TR_TICK_OK)
        return rc;
    /* SetMeleeHitCooldown Player.cs 36817. */
    p->melee_npc_hit_cooldown[npc_index] = p->item_animation;
    /* ApplyAttackCooldown Player.cs 37019. */
    cd = tr_f64_to_i32((double)p->item_animation_max * 0.33);
    if (cd < 1)
        cd = 1;
    p->attack_cd = cd;
    (void)dmg_done;
    return TR_TICK_OK;
}

static int melee_hit_npcs(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          const tr_tick_item_t *it, int32_t rx, int32_t ry,
                          int32_t rw, int32_t rh, int32_t original_damage,
                          float knock_back)
{
    int32_t i;
    tr_tick_npc_t *n;
    int rc;

    /* ItemCheck_MeleeHitNPCs Player.cs 36820. */
    for (i = 0; i < TR_NPC_SLOTS && i < sim->npc_count; i++) {
        n = &sim->npcs[i];
        if (!n->active)
            continue;
        if (n->immune[p->who_am_i] != 0)
            continue;
        if (p->melee_npc_hit_cooldown[i] > 0)
            continue;
        if (p->attack_cd > 0)
            continue;
        n->position.x += n->net_offset.x;
        n->position.y += n->net_offset.y;
        rc = process_hit_npc(sim, p, it, rx, ry, rw, rh, original_damage,
                             knock_back, i);
        n->position.x -= n->net_offset.x;
        n->position.y -= n->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int use_buckets(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;
    int32_t i;
    int32_t j;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t liquid_type;
    int rc;
    tr_world_t *w;

    /* Player.ItemCheck_UseBuckets Player.cs 38698. The type list is the C#
     * body gate (Player.cs 38706): a non-bucket item returns, it does not
     * fail. The ItemCheck call site (Player.cs 36309) has no gate. */
    if (it->type != 205 && it->type != 206 && it->type != 207 && it->type != 1128
        && it->type != 3031 && it->type != 3032 && it->type != 4820
        && it->type != 4872 && it->type != 5302 && it->type != 5303
        && it->type != 5304 && it->type != 5364)
        return TR_TICK_OK;
    if (p->no_building)
        return TR_TICK_OK;
    if (!tile_in_item_range(sim, p, it))
        return TR_TICK_OK;
    item_icon_cache_update(sim, p, it->type);
    if (p->item_time != 0 || p->item_animation <= 0 || !p->control_use_item)
        return TR_TICK_OK;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = wu_w(sim);
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!wu_in_array(w, tx, ty))
        return TR_TICK_OK;
    if ((it->type == 205 && !wu_shimmer(w, tx, ty))
        || (it->type == 3032 && wu_liq_type(w, tx, ty) == 0)
        || (it->type == 3032 && wu_shimmer(w, tx, ty))
        || (it->type == 4872 && wu_lava(w, tx, ty))
        || (it->type == 5303 && wu_honey(w, tx, ty))
        || it->type == 5304) {
        int sponge;

        num = wu_liq_type(w, tx, ty);
        num2 = 0;
        sponge = (it->type == 3032 || it->type == 4872 || it->type == 5303
                  || it->type == 5304) ? 1 : 0;
        for (i = tx - 1; i <= tx + 1; i++) {
            for (j = ty - 1; j <= ty + 1; j++) {
                if (!wu_in_array(w, i, j))
                    continue;
                if (wu_liq_type(w, i, j) == num)
                    num2 += (int32_t)wu_liq(w, i, j);
            }
        }
        if (wu_liq(w, tx, ty) <= 0 || (num2 <= 100 && !sponge))
            return TR_TICK_OK;
        liquid_type = wu_liq_type(w, tx, ty);
        if (!sponge) {
            if (wu_honey(w, tx, ty) && it->type == 205) {
                it->stack--;
                rc = put_item_from_usage(sim, p, 1128, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (wu_lava(w, tx, ty) && it->type == 205) {
                it->stack--;
                rc = put_item_from_usage(sim, p, 207, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                if (wu_shimmer(w, tx, ty) && it->type == 205)
                    return TR_TICK_OK;
                it->stack--;
                rc = put_item_from_usage(sim, p, 206, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        /* SoundEngine.PlaySound is culled under Main.dedServ. */
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        num3 = (int32_t)wu_liq(w, tx, ty);
        wu_set_liq(w, tx, ty, 0);
        if (wu_lava(w, tx, ty))
            wu_set_liq_type(w, tx, ty, 0);
        if (wu_honey(w, tx, ty))
            wu_set_liq_type(w, tx, ty, 0);
        rc = tr_tick_square_tile_frame_reset(sim, tx, ty, 0);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_liquid_add_water(sim, tx, ty);
        if (rc != TR_TICK_OK)
            return rc;
        if (num3 >= 255)
            return TR_TICK_OK;
        for (i = tx - 1; i <= tx + 1; i++) {
            for (j = ty - 1; j <= ty + 1; j++) {
                int32_t num4;
                if (i == tx && j == ty)
                    continue;
                if (!wu_in_array(w, i, j))
                    continue;
                if (wu_liq(w, i, j) <= 0 || wu_liq_type(w, i, j) != num)
                    continue;
                num4 = (int32_t)wu_liq(w, i, j);
                if (num4 + num3 > 255)
                    num4 = 255 - num3;
                num3 += num4;
                wu_set_liq(w, i, j, (uint8_t)(wu_liq(w, i, j) - (uint8_t)num4));
                wu_set_liq_type(w, i, j, liquid_type);
                if (wu_liq(w, i, j) == 0) {
                    if (wu_lava(w, i, j))
                        wu_set_liq_type(w, i, j, 0);
                    if (wu_honey(w, i, j))
                        wu_set_liq_type(w, i, j, 0);
                }
                rc = tr_tick_square_tile_frame_reset(sim, i, j, 0);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_liquid_add_water(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (wu_liq(w, tx, ty) >= 200)
        return TR_TICK_OK;
    if (wu_nactive(w, tx, ty) && wu_solid(sim, wu_type(w, tx, ty))
        && !wu_solid_top(sim, wu_type(w, tx, ty)) && wu_type(w, tx, ty) != 546)
        return TR_TICK_OK;
    if (it->type == 207 || it->type == 4820) {
        if (wu_liq(w, tx, ty) == 0 || wu_liq_type(w, tx, ty) == 1) {
            wu_set_liq_type(w, tx, ty, 1);
            wu_set_liq(w, tx, ty, 255);
            rc = tr_tick_square_tile_frame(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
            if (it->type != 4820) {
                it->stack--;
                rc = put_item_from_usage(sim, p, 205, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 206 || it->type == 3031) {
        if (wu_liq(w, tx, ty) == 0 || wu_liq_type(w, tx, ty) == 0) {
            wu_set_liq_type(w, tx, ty, 0);
            wu_set_liq(w, tx, ty, 255);
            rc = tr_tick_square_tile_frame(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
            if (it->type != 3031) {
                it->stack--;
                rc = put_item_from_usage(sim, p, 205, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 1128 || it->type == 5302) {
        if (wu_liq(w, tx, ty) == 0 || wu_liq_type(w, tx, ty) == 2) {
            wu_set_liq_type(w, tx, ty, 2);
            wu_set_liq(w, tx, ty, 255);
            rc = tr_tick_square_tile_frame(sim, tx, ty);
            if (rc != TR_TICK_OK)
                return rc;
            if (it->type != 5302) {
                it->stack--;
                rc = put_item_from_usage(sim, p, 205, p->selected_item);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 5364
        && (wu_liq(w, tx, ty) == 0 || wu_liq_type(w, tx, ty) == 3)) {
        wu_set_liq_type(w, tx, ty, 3);
        wu_set_liq(w, tx, ty, 255);
        rc = tr_tick_square_tile_frame(sim, tx, ty);
        if (rc != TR_TICK_OK)
            return rc;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

/* Per-call result of release_npc (reset at its top): per thread. */
static _Thread_local int32_t s_release_slot = -1;

static int release_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                       int32_t y, int32_t type, int32_t style)
{
    int32_t slot;
    int rc;

    /* NPC.ReleaseNPC NPC.cs 61140 / CanReleaseNPCs 61111. netMode 0. */
    s_release_slot = -1;
    if (type < 0)
        return TR_TICK_OK;
    if (!tr_npc_can_release_npcs(sim, p->who_am_i))
        return TR_TICK_OK;
    if (type == 583 || type == 584 || type == 585) {
        rc = tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, 2.0f, 0.0f, 255, &slot);
    s_release_slot = slot;
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
            sim->npcs[slot].release_owner = (int16_t)p->who_am_i;
            rc = tr_npc_target_closest(sim, &sim->npcs[slot], 1);
            if (rc != TR_TICK_OK)
                return rc;
            sim->npcs[slot].ai[3] = 0.0f;
        }
        return TR_TICK_OK;
    }
    if (type == 356) {
        rc = tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, (float)style, 0.0f,
                        255, &slot);
    s_release_slot = slot;
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP)
            sim->npcs[slot].release_owner = (int16_t)p->who_am_i;
        return TR_TICK_OK;
    }
    if (type == 148) {
        int32_t num3;

        num3 = type + tr_rng_next_max(&sim->main_rand, 2, 61164u);
        rc = tr_npc_new(sim, x, y, num3, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    s_release_slot = slot;
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP)
            sim->npcs[slot].release_owner = (int16_t)p->who_am_i;
        return TR_TICK_OK;
    }
    if (type == 614) {
        int32_t num2;
        int32_t st;

        st = style;
        rc = tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    s_release_slot = slot;
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
            return TR_TICK_OK;
        sim->npcs[slot].release_owner = (int16_t)p->who_am_i;
        num2 = p->direction;
        if (st > 2) {
            st -= 2;
            sim->npcs[slot].spawned_from_statue = 1;
            sim->npcs[slot].can_be_replaced_by_other_npcs = 1;
        }
        if (st == 1)
            num2 = 1;
        if (st == 2)
            num2 = -1;
        sim->npcs[slot].direction = num2;
        sim->npcs[slot].sprite_direction = num2;
        return TR_TICK_OK;
    }
    rc = tr_npc_new(sim, x, y, type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    s_release_slot = slot;
    if (rc != TR_TICK_OK)
        return rc;
    if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP)
        sim->npcs[slot].release_owner = (int16_t)p->who_am_i;
    return TR_TICK_OK;
}

int tr_player_release_npc(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x, int32_t y,
                          int32_t type, int32_t style, int32_t *out_slot)
{
    /* NPC.ReleaseNPC for callers outside ItemCheck (Item.GetShimmered). */
    int rc = release_npc(sim, p, x, y, type, style);
    if (out_slot)
        *out_slot = s_release_slot;
    return rc;
}

static int release_critter(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it)
{
    int32_t mx;
    int32_t my;
    int32_t i;
    int32_t j;
    int rc;

    /* Player.ItemCheck_ReleaseCritter Player.cs 36649. */
    if (it->make_npc == 614) {
        int32_t cx;
        int32_t by;

        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        cx = (int32_t)(p->position.x + (float)(p->width / 2));
        by = (int32_t)(p->position.y + (float)p->height);
        return release_npc(sim, p, cx, by, it->make_npc, it->place_style);
    }
    if (!tile_in_item_range(sim, p, it))
        return TR_TICK_OK;
    mouse_world(sim, p, &mx, &my);
    i = mx / 16;
    j = my / 16;
    if (!sim->ck)
        return TR_TICK_OK;
    if (wu_solid_tile(sim, i, j))
        return TR_TICK_OK;
    rc = apply_item_time(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    return release_npc(sim, p, mx, my, it->make_npc, it->place_style);
}

static int wiring_in_range(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    float tx;
    float ty;
    float boost;
    float rx;
    float ry;
    float br;

    tx = (float)sim->world.player_tile_target_x;
    ty = (float)sim->world.player_tile_target_y;
    boost = (float)it->tile_boost;
    rx = (float)sim->world.player_tile_range_x;
    ry = (float)sim->world.player_tile_range_y;
    br = (float)p->block_range;
    if (p->position.x / 16.0f - rx - boost - br > tx)
        return 0;
    if ((p->position.x + (float)p->width) / 16.0f + rx + boost - 1.0f + br < tx)
        return 0;
    if (p->position.y / 16.0f - ry - boost - br > ty)
        return 0;
    if ((p->position.y + (float)p->height) / 16.0f + ry + boost - 2.0f + br < ty)
        return 0;
    return 1;
}

static int can_do_wire_here(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;

    /* Player.CanDoWireStuffHere Player.cs 39202. */
    if (!sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!wu_in_world(w, x, y, 0))
        return 0;
    if (!sim->world.npc_downed_golem_boss && wu_wall(w, x, y) == 87)
        return 0;
    return 1;
}

/* Item.SetDefaults() (type 0): SetDefaults, then Item.cs 48331-48334 sets
 * playerIndexTheItemIsReservedFor to myPlayer outside multiplayer. */
static int item_set_defaults_air(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    int rc = tr_item_set_defaults_in_place(sim,it, 0);
    if (rc != TR_TICK_OK)
        return rc;
    it->player_index_the_item_is_reserved_for =
        (sim->world.net_mode == 1 || sim->world.net_mode == 2) ? 255 : sim->world.my_player;
    return TR_TICK_OK;
}

static int use_wiring_tools(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;
    int32_t i;
    int32_t wire_slot;
    int rc;
    tr_world_t *w;

    /* ItemCheck_UseWiringTools Player.cs 39046. */
    if (it->type != 509 && it->type != 510 && it->type != 849 && it->type != 850
        && it->type != 851 && it->type != 3612 && it->type != 3620
        && it->type != 3625)
        return TR_TICK_OK;
    if (!wiring_in_range(sim, p, it))
        return TR_TICK_OK;
    item_icon_cache_update(sim, p, it->type);
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    if (!can_do_wire_here(sim, tx, ty) || p->item_animation <= 0
        || p->item_time != 0 || !p->control_use_item)
        return TR_TICK_OK;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = wu_w(sim);
    if (it->type == 509) {
        wire_slot = -1;
        for (i = 0; i < 58; i++) {
            if (p->inventory[i].stack > 0 && p->inventory[i].type == 530) {
                wire_slot = i;
                break;
            }
        }
        if (wire_slot >= 0 && !wu_wire_red(w, tx, ty)) {
            wu_set_wire_red(w, tx, ty, 1);
            p->inventory[wire_slot].stack--;
            if (p->inventory[wire_slot].stack <= 0) {
                /* inventory[num3].SetDefaults() Player.cs 39081. */
                rc = item_set_defaults_air(sim, &p->inventory[wire_slot]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 850 || it->type == 851 || it->type == 3612) {
        /* Blue, green and yellow wrench Player.cs 39088-39148, one Wire (530) consumed.
         * WorldGen.PlaceWire2 WorldGen.cs 41866-41875
         * WorldGen.PlaceWire3 WorldGen.cs 41895-41904
         * WorldGen.PlaceWire4 WorldGen.cs 41924-41933 */
        uint32_t mask = it->type == 850 ? TR_STATE_WIRE_BLUE
                        : it->type == 851 ? TR_STATE_WIRE_GREEN : TR_STATE_WIRE_YELLOW;
        size_t id;
        wire_slot = -1;
        for (i = 0; i < 58; i++) {
            if (p->inventory[i].stack > 0 && p->inventory[i].type == 530) {
                wire_slot = i;
                break;
            }
        }
        if (wire_slot < 0 || !wu_in_array(w, tx, ty))
            return TR_TICK_OK;
        id = wu_id(w, tx, ty);
        if ((w->state[id].bits & mask) != 0)
            return TR_TICK_OK;
        w->state[id].bits |= mask;
        tr_tick_dirty_xy(tx, ty);
        p->inventory[wire_slot].stack--;
        if (p->inventory[wire_slot].stack <= 0) {
            rc = item_set_defaults_air(sim, &p->inventory[wire_slot]);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return apply_item_time(sim, p, it);
    }
    if (it->type == 510) {
        /* Wire Cutter Player.cs 39150-39171: the first of KillActuator,
         * KillWire4, KillWire3, KillWire2, KillWire that removes something
         * drops its item (849 or 530) and makes 5 dust 50.
         * WorldGen.KillActuator WorldGen.cs 41819-41835
         * WorldGen.KillWire WorldGen.cs 41848-41864
         * WorldGen.KillWire2 WorldGen.cs 41877-41893
         * WorldGen.KillWire3 WorldGen.cs 41906-41922
         * WorldGen.KillWire4 WorldGen.cs 41935-41951 */
        static const uint32_t order[5] = { TR_STATE_ACTUATOR, TR_STATE_WIRE_YELLOW,
                                           TR_STATE_WIRE_GREEN, TR_STATE_WIRE_BLUE,
                                           TR_STATE_WIRE_RED };
        size_t id;
        int32_t n;
        if (!wu_in_array(w, tx, ty))
            return TR_TICK_OK;
        id = wu_id(w, tx, ty);
        for (n = 0; n < 5; n++) {
            int32_t slot = 0;
            int32_t k;
            if ((w->state[id].bits & order[n]) == 0)
                continue;
            w->state[id].bits &= ~order[n];
            tr_tick_dirty_xy(tx, ty);
            if (sim->world.net_mode != 1) {
                rc = tr_item_new_item(sim, tx * 16, ty * 16, 16, 16, n == 0 ? 849 : 530,
                                      1, 0, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 5; k++) {
                int32_t dslot = -1;
                rc = tr_npc_dust_new(sim, (float)(tx * 16), (float)(ty * 16), 16, 16, 50,
                                     0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return apply_item_time(sim, p, it);
        }
        return TR_TICK_OK;
    }
    if (it->type == 3620) {
        /* Actuation Rod Player.cs 39182-39192: Wiring.Actuate when the
         * rod lock allows it; a toggle locks the rod to the new setting. */
        size_t id;
        int flag;
        int ok = 0;
        if (!wu_in_array(w, tx, ty))
            return TR_TICK_OK;
        id = wu_id(w, tx, ty);
        if ((w->state[id].bits & TR_STATE_ACTUATOR) == 0)
            return TR_TICK_OK;
        flag = (w->state[id].bits & TR_STATE_ACTUATED) != 0;
        if (p->actuation_rod_lock && (int)p->actuation_rod_lock_setting != flag)
            return TR_TICK_OK;
        rc = tr_wiring_actuate(sim, tx, ty, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (!ok || flag == ((w->state[id].bits & TR_STATE_ACTUATED) != 0))
            return TR_TICK_OK;
        p->actuation_rod_lock = 1;
        p->actuation_rod_lock_setting = (w->state[id].bits & TR_STATE_ACTUATED) == 0;
        return apply_item_time(sim, p, it);
    }
    if (it->type == 849) {
        /* Actuator. Player.cs 39169-39177, WorldGen.PlaceActuator. */
        uint32_t *bits;
        if (it->stack <= 0 || !wu_in_array(w, tx, ty))
            return TR_TICK_OK;
        bits = &w->state[wu_id(w, tx, ty)].bits;
        if ((*bits & TR_STATE_ACTUATOR) != 0)
            return TR_TICK_OK;
        *bits |= TR_STATE_ACTUATOR;
        tr_tick_dirty_xy(tx, ty);
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        it->stack--;
        if (it->stack <= 0) {
            /* sItem.SetDefaults() Player.cs 39179. */
            rc = item_set_defaults_air(sim, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 3625) {
        /* Multicolor Wrench, Player.cs 39192-39203: ApplyItemTime, then
         * MassWireOperation(point, point) with the Actuator bit masked out
         * of WiresUI.Settings.ToolMode (Red on a tape). */
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_wiring_mass_wire_operation(sim, tx, ty, tx, ty, p, 1 & ~16);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED UseWiringTools type %d Player.cs:39046",
                            (int)it->type);
}

int tr_player_mow_grass_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Player.MowGrassTile Player.cs:17185. CanKillTile(MowingTheGrass)
     * (WorldGen.cs:45073) is true for types 2 and 109, the only types the
     * switch changes, and the plain CanKillTile has no side effects. The
     * tile's type is read whether or not it is active. */
    tr_world_t *w;
    size_t id;
    int32_t t;
    int32_t next;
    int32_t num;
    int32_t i;

    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = wu_w(sim);
    if (!wu_in_array(w, x, y))
        return TR_TICK_OK;
    id = tr_tile_id(w, x, y);
    t = (int32_t)w->tile_type[id];
    next = t == 2 ? 477 : t == 109 ? 492 : 0;
    if (next == 0)
        return TR_TICK_OK;
    /* KillTile_GetTileDustAmount(fail: true) and KillTile_MakeTileDust on
     * the unchanged tile. */
    num = tr_worldgen_kill_tile_dust_amount(t, w->state[id].frame_x, 1);
    for (i = 0; i < num; i++)
        TR_TRY(tr_world_make_tile_dust(sim, x, y, t, w->state[id].frame_x,
                                       w->state[id].frame_y,
                                       (int32_t)w->liquid[id].amount));
    w->tile_type[id] = (uint16_t)next;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
    return TR_TICK_OK;
}

static int use_lawn_mower(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          tr_tick_item_t *it)
{
    int32_t tx;
    int32_t ty;
    int rc;
    tr_world_t *w;

    /* ItemCheck_UseLawnMower Player.cs 39213. */
    if (it->type != 4049)
        return TR_TICK_OK;
    if (!wiring_in_range(sim, p, it))
        return TR_TICK_OK;
    if (p->item_animation <= 0 || p->item_time != 0 || !p->control_use_item)
        return TR_TICK_OK;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    w = wu_w(sim);
    tx = sim->world.player_tile_target_x;
    ty = sim->world.player_tile_target_y;
    (void)w;
    TR_TRY(tr_player_mow_grass_tile(sim, tx, ty));
    rc = apply_item_time(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static float instrument_pitch(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    float vx;
    float vy;
    float dx;
    float dy;
    float dist;
    float denom;
    double notes;

    vx = p->position.x + (float)p->width * 0.5f;
    vy = p->position.y + (float)p->height * 0.5f;
    dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
    dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
    /* num * num + num2 * num2 is a float sum before Math.Sqrt. */
    dist = dx * dx + dy * dy;
    dist = (float)sqrt((double)dist);
    denom = (float)sim->world.screen_height / 1.0f;
    dist /= denom / 2.0f;
    if (dist > 1.0f)
        dist = 1.0f;
    dist = dist * 2.0f - 1.0f;
    if (dist < -1.0f)
        dist = -1.0f;
    if (dist > 1.0f)
        dist = 1.0f;
    notes = (double)sim->world.player_music_notes;
    if (notes < 1.0)
        notes = 6.0;
    dist = (float)cs_math_round((double)dist * notes);
    return dist / (float)notes;
}

static int play_instruments(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    float vx;
    float vy;
    float dx;
    float dy;
    float dist;
    float denom;
    int rc;

    /* ItemCheck_PlayInstruments Player.cs 38846. Headless early-out is
     * off; Zoom is 1 after the dedicated stub. Writes musicDist. */
    vx = p->position.x + (float)p->width * 0.5f;
    vy = p->position.y + (float)p->height * 0.5f;
    dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
    dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
    /* num * num + num2 * num2 is a float sum before Math.Sqrt. */
    dist = dx * dx + dy * dy;
    dist = (float)sqrt((double)dist);
    denom = (float)sim->world.screen_height / 1.0f;
    dist /= denom / 2.0f;
    if (dist > 1.0f)
        dist = 1.0f;
    p->music_dist = dist;
    if (p->item_animation > 0 && p->item_time == 0
        && (it->type == 508 || it->type == 507)) {
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.music_pitch = instrument_pitch(sim, p);
        /* PlaySound / NetMessage are culled under Main.dedServ / netMode 0. */
    }
    if (p->item_animation <= 0 || p->mouse_interface)
        return TR_TICK_OK;
    if (sim->world.mouse_left && sim->world.mouse_left_release) {
        if (it->type == 1305) {
            sim->world.music_pitch = instrument_pitch(sim, p);
        }
        /* 4057 / 4372: PlayGuitarChord (Player.cs 38906-38917) only picks a
         * sound; sound and NetMessage are culled. */
    }
    /* 4715 (Player.cs 38920-38931) PlayGuitarChord and 4673 on a drum set
     * (38947-38963) PlayDrums: sound only. */
    return TR_TICK_OK;
}

static int use_teleport_rod(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    tr_tick_vec2_t point;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int rc;

    /* ItemCheck_UseTeleportRod Player.cs 38011. */
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    if ((it->type != 1326 && it->type != 5335) || p->item_animation <= 0
        || p->item_time != 0)
        return TR_TICK_OK;
    rc = apply_item_time(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    point.x = (float)sim->world.mouse_x + sim->world.screen_position.x;
    if (p->grav_dir == 1.0f)
        point.y = (float)sim->world.mouse_y + sim->world.screen_position.y
            - (float)p->height;
    else
        point.y = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y;
    point.x -= (float)(p->width / 2);
    /* LimitPointToPlayerReachableArea Player.cs 37988. */
    {
        float cx;
        float cy;
        float vx;
        float vy;
        float ax;
        float ay;
        float scale;

        cx = p->position.x + (float)(p->width / 2);
        cy = p->position.y + (float)(p->height / 2);
        vx = point.x - cx;
        vy = point.y - cy;
        ax = vx < 0.0f ? -vx : vx;
        ay = vy < 0.0f ? -vy : vy;
        scale = 1.0f;
        if (ax > 960.0f) {
            float s = 960.0f / ax;
            if (scale > s)
                scale = s;
        }
        if (ay > 600.0f) {
            float s = 600.0f / ay;
            if (scale > s)
                scale = s;
        }
        point.x = cx + vx * scale;
        point.y = cy + vy * scale;
    }
    if (!(point.x > 50.0f)
        || !(point.x < (float)(sim->world.max_tiles_x * 16 - 50))
        || !(point.y > 50.0f)
        || !(point.y < (float)(sim->world.max_tiles_y * 16 - 50)))
        return TR_TICK_OK;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    pos.x = point.x;
    pos.y = point.y;
    {
        /* Lihzahrd wall before Plantera Player.cs:38028. */
        int32_t num = (int32_t)(point.x / 16.0f);
        int32_t num2 = (int32_t)(point.y / 16.0f);
        const tr_world_t *w = wu_w(sim);
        if (wu_in_array(w, num, num2) && wu_wall(w, num, num2) == 87
            && !sim->world.npc_downed_plant_boss
            && (sim->world.remix_world || (double)num2 > sim->world.world_surface))
            return TR_TICK_OK;
    }
    fill_collision_ctx(sim, &ctx);
    if (tr_collision_solid_collision(&ctx, pos, p->width, p->height)) {
        store_collision_ctx(sim, &ctx);
        return TR_TICK_OK;
    }
    store_collision_ctx(sim, &ctx);
    /* CombinedHooks.CanBeTeleportedTo: no mods. Teleport(point, 1)
     * Player.cs:38034; SendData is a no-op at netMode 0. */
    rc = tr_player_teleport(sim, p, point.x, point.y, 1);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type != 1326)
        return TR_TICK_OK;
    if (p->chaos_state) {
        /* Rod of Discord with Chaos State Player.cs:38040-38051. */
        int32_t reason = 13;
        p->stat_life -= p->stat_life_max2 / 7;
        if (tr_rng_next_max(&sim->main_rand, 2, 38043u) == 0) {
            int32_t sv = p->skin_variant;
            int male = sv == 0 || sv == 1 || sv == 2 || sv == 3 || sv == 8 || sv == 10;
            reason = male ? 14 : 15;
        }
        if (p->stat_life <= 0) {
            sim->death_other_reason_plus1 = reason + 1;
            rc = tr_player_kill_me(sim, p->who_am_i, 0);
            sim->death_other_reason_plus1 = 0;
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->life_regen_count = 0;
        p->life_regen_time = 0.0f;
    }
    return tr_player_add_buff(sim, p, 88, 360, 1);
}

static int use_event_items(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it)
{
    int rc;

    /* ItemCheck_UseEventItems Player.cs 36540. Sound/NewText presentation. */
    if (p->item_time != 0 || p->item_animation <= 0)
        return TR_TICK_OK;
    if (it->type == 361 || it->type == 602 || it->type == 1315) {
        /* Goblin Battle Standard, Snow Globe, Pirate Map: Main.CanStartInvasion
         * (1/2/3, ignoreDelay) Main.cs 55947-55965, StartInvasion Player.cs
         * 36542-36581. */
        int32_t inv_type = it->type == 361 ? 1 : it->type == 602 ? 2 : 3;
        int32_t n = 0;
        int32_t i;
        int32_t cap;

        if (sim->world.invasion_type != 0)
            return TR_TICK_OK;
        cap = sim->player_count;
        if (cap > TR_TICK_SIM_PLAYER_CAP)
            cap = TR_TICK_SIM_PLAYER_CAP;
        for (i = 0; i < cap; i++) {
            if (sim->players[i].active
                && sim->players[i].consumed_life_crystals >= 5)
                n++;
        }
        if (n <= 0)
            return TR_TICK_OK;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.invasion_type == 0) {
            sim->world.invasion_delay = 0;
            return tr_tick_start_invasion(sim, inv_type);
        }
        return TR_TICK_OK;
    }
    if (it->type == 1844 || it->type == 1958) {
        /* Pumpkin Moon Medallion / Naughty Present Player.cs 36584-36595,
         * 36636-36647: Main.startPumpkinMoon Main.cs 10029-10048 /
         * Main.startSnowMoon Main.cs 10050-10069 (the wave text is chat only). */
        if (sim->world.day_time || sim->world.pumpkin_moon || sim->world.snow_moon
            || sim->world.dd2_event_ongoing)
            return TR_TICK_OK;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.pumpkin_moon = it->type == 1844 ? 1 : 0;
        sim->world.snow_moon = it->type == 1958 ? 1 : 0;
        sim->world.blood_moon = 0;
        sim->world.invasion_progress = -1;
        sim->world.invasion_progress_display_left = 0;
        sim->world.invasion_progress_alpha = 0.0f;
        sim->world.invasion_progress_icon = 0;
        sim->world.npc_total_invasion_points = 0.0f;
        sim->world.npc_wave_kills = 0.0f;
        sim->world.npc_wave_number = 1;
        return TR_TICK_OK;
    }
    if (it->type == 2767) {
        if (!sim->world.day_time || sim->world.eclipse)
            return TR_TICK_OK;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.eclipse = 1;
        return TR_TICK_OK;
    }
    if (it->type == 4271) {
        if (sim->world.day_time || sim->world.blood_moon)
            return TR_TICK_OK;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.blood_moon = 1;
        if (sim->world.moon_phase == 4)
            sim->world.moon_phase = 5;
        return TR_TICK_OK;
    }
    if (it->type == 3601) {
        /* Player.cs 36627-36634: WorldGen.StartImpendingDoom(720) in
         * single player; the sound is presentation. */
        if (!sim->world.npc_downed_golem_boss || !sim->world.hard_mode
            || tr_npc_any_danger(sim, 0) || tr_npc_anyone_near_cultists(sim))
            return TR_TICK_OK;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.net_mode == 0)
            return tr_world_start_impending_doom(sim, 720);
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int use_combat_book(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it)
{
    int rc;

    /* ItemCheck_UseCombatBook Player.cs 37888. NewText is presentation. */
    if (!sim->world.npc_combat_book_was_used && it->type == 4382
        && p->item_animation > 0 && p->item_time == 0) {
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.npc_combat_book_was_used = 1;
    }
    if (!sim->world.npc_combat_book_volume_two_was_used && it->type == 5336
        && p->item_animation > 0 && p->item_time == 0) {
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.npc_combat_book_volume_two_was_used = 1;
    }
    return TR_TICK_OK;
}

static int emit_hammush(tr_tick_sim_t *sim, tr_tick_player_t *p,
                        const tr_tick_item_t *it, int32_t rx, int32_t ry,
                        int32_t rw, int32_t rh, int32_t damage)
{
    int32_t num;
    int32_t slot;
    int rc;
    float num2 = 0.0f;
    float num3 = 0.0f;
    float num4 = 0.0f;
    float num5 = 0.0f;
    float x;
    float y;

    /* ItemCheck_EmitHammushProjectiles Player.cs 37132. */
    if (it->type != 787)
        return TR_TICK_OK;
    num = p->item_animation_max;
    if (p->item_animation != (int32_t)((double)num * 0.1)
        && p->item_animation != (int32_t)((double)num * 0.3)
        && p->item_animation != (int32_t)((double)num * 0.5)
        && p->item_animation != (int32_t)((double)num * 0.7)
        && p->item_animation != (int32_t)((double)num * 0.9))
        return TR_TICK_OK;
    if (p->item_animation == (int32_t)((double)num * 0.9))
        num2 = -7.0f;
    if (p->item_animation == (int32_t)((double)num * 0.7)) {
        num2 = -6.0f;
        num3 = 2.0f;
    }
    if (p->item_animation == (int32_t)((double)num * 0.5)) {
        num2 = -4.0f;
        num3 = 4.0f;
    }
    if (p->item_animation == (int32_t)((double)num * 0.3)) {
        num2 = -2.0f;
        num3 = 6.0f;
    }
    if (p->item_animation == (int32_t)((double)num * 0.1))
        num3 = 7.0f;
    if (p->item_animation == (int32_t)((double)num * 0.7))
        num5 = 26.0f;
    if (p->item_animation == (int32_t)((double)num * 0.3)) {
        num5 -= 4.0f;
        num4 -= 20.0f;
    }
    if (p->item_animation == (int32_t)((double)num * 0.1))
        num4 += 6.0f;
    if (p->direction == -1) {
        if (p->item_animation == (int32_t)((double)num * 0.9))
            num5 -= 8.0f;
        if (p->item_animation == (int32_t)((double)num * 0.7))
            num5 -= 6.0f;
    }
    num2 *= 1.5f;
    num3 *= 1.5f;
    num5 *= (float)p->direction;
    num4 *= p->grav_dir;
    x = (float)(rx + rw / 2) + num5;
    y = (float)(ry + rh / 2) + num4;
    /* Projectile 131 is admitted by tr_projectile_new_supported_type
     * (projectile_new.c: "Mushroom spore 131"); SetDefaults inside
     * tr_projectile_new fails closed if a type loses support. */
    rc = tr_projectile_new(sim, x, y, (float)p->direction * num3, num2 * p->grav_dir, 131,
                           damage / 2, 0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* GetProjectileSource_Item(sItem): ApplyStatsFromSource
     * (Projectile.TML.cs 119) sets crit and originalDamage. */
    if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
        return tr_player_apply_item_stats(sim, p, &sim->projectiles[slot], it);
    return TR_TICK_OK;
}

static int minion_alt_feature_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  tr_tick_item_t *it, int c_shoot)
{
    int32_t mx;
    int32_t my;
    int32_t i;
    int32_t best;
    int32_t n;
    float best_d;
    float d;
    int rc;

    /* ItemCheck_MinionAltFeatureUse Player.cs 41124. */
    if (!(it->shoot > 0 && tr_proj_sets_minion_targetting_feature(it->shoot)
          && p->alt_function_use == 2 && c_shoot && p->item_time == 0))
        return TR_TICK_OK;
    rc = apply_item_time(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    mouse_world(sim, p, &mx, &my);
    best = -1;
    best_d = 0.0f;
    n = sim->npc_count;
    if (n > TR_NPC_SLOTS)
        n = TR_NPC_SLOTS;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        int32_t left;
        int32_t top;
        int32_t right;
        int32_t bottom;
        float px;
        float py;

        if (!npc->active || !npc->chaseable || npc->life_max <= 5)
            continue;
        if (npc->dont_take_damage || npc->friendly || npc->immortal)
            continue;
        left = (int32_t)npc->position.x;
        top = (int32_t)npc->position.y;
        right = left + npc->width;
        bottom = top + npc->height;
        px = (float)mx;
        py = (float)my;
        if (px < (float)left)
            d = (float)left - px;
        else if (px > (float)right)
            d = px - (float)right;
        else
            d = 0.0f;
        {
            float dy;

            if (py < (float)top)
                dy = (float)top - py;
            else if (py > (float)bottom)
                dy = py - (float)bottom;
            else
                dy = 0.0f;
            d = (float)sqrt((double)(d * d + dy * dy));
        }
        if (best == -1 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    /* MinionNPCTargetAim Player.cs 47415. */
    if (p->minion_attack_target_npc == best)
        p->minion_attack_target_npc = -1;
    else
        p->minion_attack_target_npc = best;
    return TR_TICK_OK;
}

static int turret_alt_feature_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  tr_tick_item_t *it, int c_shoot)
{
    int32_t i;
    int32_t n;
    int rc;

    /* ItemCheck_TurretAltFeatureUse Player.cs 41135. */
    if (!(it->shoot > 0 && tr_proj_sets_turret_feature(it->shoot)
          && p->alt_function_use == 2 && c_shoot && p->item_time == 0))
        return TR_TICK_OK;
    rc = apply_item_time(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < n && i < 1000; i++) {
        tr_tick_projectile_t *proj = &sim->projectiles[i];

        if (proj->active && proj->owner == sim->world.my_player
            && tr_proj_sets_turret_feature(proj->type)) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int owner_only_code(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it, int32_t weapon_damage,
                           int32_t frame_w, int32_t frame_h)
{
    int flag;
    int dont_attack;
    int32_t rx = 0;
    int32_t ry = 0;
    int32_t rw = 0;
    int32_t rh = 0;
    float knock_back;
    int32_t i;
    int rc;

    /* ItemCheck_OwnerOnlyCode Player.cs 36234. */
    flag = 1;
    if ((it->type == 65 || it->type == 676 || it->type == 723 || it->type == 724
         || it->type == 757 || it->type == 674 || it->type == 675
         || it->type == 989 || it->type == 1226 || it->type == 1227)
        && !(p->item_animation == p->item_animation_max && p->item_animation > 0))
        flag = 0;
    if (it->type == 5097 && p->item_animation == p->item_animation_max
        && p->item_animation > 0)
        p->batbat_can_heal = 1;
    if (it->type == 5094 && p->item_animation == p->item_animation_max
        && p->item_animation > 0)
        p->spawn_tentacle_spikes = 1;
    if (it->type == 795 && p->item_animation == p->item_animation_max
        && p->item_animation > 0)
        p->spawn_blood_butcherer = 1;
    if (it->type == 121 && p->item_animation == p->item_animation_max
        && p->item_animation > 0)
        p->spawn_volcano_explosion = 1;
    if (it->type == 155 && p->item_animation == p->item_animation_max
        && p->item_animation > 0)
        p->spawn_muramasa_cut = 1;
    if (it->type == 3852) {
        /* Player.cs 36256. ItemUsesThisAnimation is schema-skipped 0. */
        if (p->alt_function_use == 2
            && !(p->item_animation == p->item_animation_max
                 && p->item_animation > 0))
            flag = 0;
    }
    if (it->type == 5451 && p->owned_projectile_counts[1020] > 0)
        flag = 0;
    if (!tr_item_defaults_use_limit_per_animation_is_null((uint32_t)it->type)) {
        /* ItemUsesThisAnimation restores 0. Player.cs 36283. */
        if (0 >= tr_item_defaults_use_limit_per_animation((uint32_t)it->type))
            flag = 0;
    }
    rc = turret_alt_feature_use(sim, p, it, flag);
    if (rc != TR_TICK_OK)
        return rc;
    rc = minion_alt_feature_use(sim, p, it, flag);
    if (rc != TR_TICK_OK)
        return rc;
    {
        int flag2 = (p->item_animation > 0 && p->item_time == 0 && flag) ? 1 : 0;
        if (it->shoots_every_use)
            flag2 = (p->item_animation == p->item_animation_max
                     && p->item_animation > 0) ? 1 : 0;
        if (it->shoot > 0 && flag2) {
            rc = tr_player_item_check_shoot(sim, p, it, weapon_damage);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    rc = use_wiring_tools(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_lawn_mower(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = play_instruments(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if ((it->type >= 205 && it->type <= 207) || it->type == 1128
        || it->type == 3031 || it->type == 3032 || it->type == 4820
        || it->type == 4872 || it->type == 5302 || it->type == 5303
        || it->type == 5304 || it->type == 5364) {
        rc = use_buckets(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!p->channel) {
        p->tool_time = p->item_time;
    } else {
        /* Player.cs 36313. CombinedHooks.TotalUseTime. */
        p->tool_time--;
        if (p->tool_time < 0)
            p->tool_time = tr_player_total_use_time(sim, p, (float)it->use_time, it);
    }
    if (it->type == 5451 && p->owned_projectile_counts[1020] > 0 && p->control_use_item
        && p->item_time == 0 && !p->mouse_interface) {
        /* ItemCheck_TryDestroyingDrones. Player.cs 37776-37787. */
        int32_t k;

        for (k = 0; k < 1000 && k < sim->projectile_count; k++) {
            tr_tick_projectile_t *q = &sim->projectiles[k];

            if (q->owner == p->who_am_i && q->type == 1020) {
                rc = tr_projectile_kill(sim, q);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        p->release_use_item = 0;
    }
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711) {
        rc = tr_tick_player_item_check_use_mining_tools(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = use_teleport_rod(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type == 29 || it->type == 109 || it->type == 1291) {
        rc = tr_player_item_check_use_life_mana_crystals(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 3335 && p->item_animation > 0 && !p->extra_accessory
        && tr_main_expert_mode(sim) && p->item_time == 0) {
        /* ItemCheck_UseDemonHeart Player.cs 37734-37741 (pf-consume-b
         * classic no-op, pf-expert-hurt in an expert world). */
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        p->extra_accessory = 1;
    }
    if (it->type == 5289 && p->item_animation > 0 && p->item_time == 0) {
        /* ItemCheck_UseMinecartPowerUp Player.cs 37736-37747: unlock the
         * super cart, then QuickSpawnItem(3353) (Player.cs 5273-5281). */
        int32_t islot;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        p->unlocked_super_cart = 1;
        rc = tr_item_new_item(sim, tr_f32_to_i32(p->position.x), tr_f32_to_i32(p->position.y),
                              p->width, p->height, 3353, 1, -1, &islot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 5043 && p->item_animation > 0 && !p->unlocked_biome_torches
        && p->item_time == 0) {
        /* ItemCheck_UseTorchGodsFavor Player.cs 37758-37774: UsingBiomeTorches
         * = true is builderAccStatus[11] = 0 (Player.cs 2760-2769); netMode 0
         * registers a Torch God (NPC 664) kill in the bestiary. */
        tr_tick_npc_t god;
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        p->unlocked_biome_torches = 1;
        p->builder_acc_status[11] = 0;
        memset(&god, 0, sizeof(god));
        god.type = 664;
        god.net_id = 664;
        rc = tr_bestiary_register_kill(sim, &god);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 5326 && p->item_animation > 0 && !p->ate_artisan_bread
        && p->item_time == 0) {
        /* ItemCheck_UseArtisanLoaf Player.cs 37749-37756. */
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        p->ate_artisan_bread = 1;
    }
    rc = use_event_items(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_player_item_check_use_boss_spawners(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_combat_book(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type == 5343 && !sim->world.npc_peddlers_satchel_was_used
        && p->item_animation > 0 && p->item_time == 0) {
        /* ItemCheck_UsePeddlersSatchel Player.cs 37923-37935 (netMode 0;
         * Main.NewText is chat). */
        rc = apply_item_time(sim, p, it);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.npc_peddlers_satchel_was_used = 1;
    }
    if ((it->type == 4829 || it->type == 4830 || it->type == 4910) && p->item_animation > 0) {
        /* ItemCheck_UsePetLicenses Player.cs 37911-37921, LicenseOrExchangePet
         * 37923-37929, NPC.UnlockOrExchangePet (netMode 0). */
        uint8_t *bought = it->type == 4829 ? &sim->world.npc_bought_cat
                      : it->type == 4830 ? &sim->world.npc_bought_dog
                      : &sim->world.npc_bought_bunny;
        int32_t pet = it->type == 4829 ? 637 : it->type == 4830 ? 638 : 656;
        int any = 0;
        int32_t k;
        for (k = 0; k < 200 && k < TR_TICK_SIM_NPC_CAP; k++)
            if (sim->npcs[k].active && sim->npcs[k].type == pet)
                any = 1;
        if (p->item_time == 0 && (!*bought || any)) {
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
            if (*bought) {
                /* NPC.UnlockOrExchangePet NPC.cs 65336-65354: the chat text
                 * is presentation. */
                int changed = 0;
                rc = tr_npc_reroll_variation_for_type(sim, pet, &changed);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                *bought = 1;
            }
        }
    }
    if (it->type >= 5337 && it->type <= 5342 && p->item_animation > 0 && p->item_time == 0) {
        /* ItemCheck_UseShimmerPermanentItems Player.cs 37937-37973. */
        uint8_t *used = it->type == 5337 ? &p->used_aegis_crystal
                      : it->type == 5338 ? &p->used_aegis_fruit
                      : it->type == 5339 ? &p->used_arcane_crystal
                      : it->type == 5340 ? &p->used_galaxy_pearl
                      : it->type == 5341 ? &p->used_gummy_worm : &p->used_ambrosia;
        if (!*used) {
            rc = apply_item_time(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
            *used = 1;
        }
    }
    /* 4095 at itemAnimation 2: Main.LocalGolfState.ResetGolfBall
     * (Player.cs 36327, GolfState.cs 142) acts only on GetLastHitBall, set
     * by RecordSwing from GolfHelper.HitGolfBall (GolfHelper.cs 448, the
     * only caller is AI_150 Projectile.cs 36837). That shot fails closed in
     * ai_style_150.c and GolfState starts empty, so the last hit ball is
     * always null here and the reset is a no-op. */
    /* PlaceThing Player.cs 32716. Dirt/torch/wall live in item_place.c. */
    rc = tr_player_place_thing(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->make_npc > 0) {
        if (tile_in_item_range(sim, p, it))
            item_icon_cache_update(sim, p, it->type);
        if (p->item_time == 0 && p->item_animation > 0 && p->control_use_item) {
            rc = release_critter(sim, p, it);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Bone Glove crossbone attack. Player.cs 36349-36354, ApplyRangeCompensation
     * Player.cs 35540-35550, Entity.DirectionTo Entity.cs 181, Main.MouseWorld
     * Main.cs 2703-2711, ApplyStatsFromSource Projectile.TML.cs 126-137. */
    {
        int32_t bone_item = sim->player_bone_glove_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)];
        if (bone_item > 0 && p->bone_glove_timer == 0 && p->item_animation > 0 && it->damage > 0) {
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
            float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
            float vx;
            float vy;
            float nx = 0.0f;
            float ny = 0.0f;
            float len;
            float num;
            float tx;
            float ty;
            float dx;
            float dy;
            float inv;
            int32_t slot = -1;
            tr_tick_item_t src_it;
            int32_t src_dmg;

            p->bone_glove_timer = 60;
            if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
                && sim->players[sim->world.my_player].grav_dir == -1.0f)
                mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                    - (float)sim->world.mouse_y;
            /* ApplyRangeCompensation(0.2f, center, Main.MouseWorld). */
            vx = mwx - cx;
            vy = mwy - cy;
            len = (float)sqrt((double)(vx * vx + vy * vy));
            if (!((vx == 0.0f && vy == 0.0f) || (vx != vx) || (vy != vy))) {
                inv = 1.0f / len;
                nx = vx * inv;
                ny = vy * inv;
            }
            ny -= 1.0f;
            num = (float)pow((double)(len / 700.0f), 2.0) * 700.0f;
            ty = mwy + ny * num * 0.2f * 1.0f;
            tx = mwx + (0.0f - nx) * num * 0.2f * 1.0f;
            /* DirectionTo(target) * 10f. */
            dx = tx - cx;
            dy = ty - cy;
            inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
            dx *= inv;
            dy *= inv;
            dx *= 10.0f;
            dy *= 10.0f;
            rc = tr_projectile_new(sim, cx, cy, dx, dy, 532, 25, 5.0f, p->who_am_i,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            /* EntitySource_ItemUse: ApplyStatsFromSource Projectile.TML.cs 126-137. */
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP) {
                memset(&src_it, 0, sizeof(src_it));
                src_it.type = bone_item;
                src_it.crit = tr_item_defaults_crit((uint32_t)bone_item);
                sim->projectiles[slot].crit += tr_player_weapon_crit(sim, p, &src_it);
                src_it.armor_penetration = tr_item_defaults_armor_penetration((uint32_t)bone_item);
                sim->projectiles[slot].armor_penetration +=
                    tr_player_weapon_armor_pen(sim, p, &src_it);
                src_dmg = tr_item_defaults_damage((uint32_t)bone_item);
                if (src_dmg >= 0)
                    sim->projectiles[slot].original_damage = src_dmg;
                sim->proj_original_crit[slot] += src_it.crit;
                sim->proj_original_armor_pen[slot] += src_it.armor_penetration;
            }
        }
    }
    if (((it->damage < 0 || it->type <= 0 || it->no_melee)
         && it->type != 1450 && !tr_item_sets_catching_tool(it->type)
         && it->type != 3542 && it->type != 3779)
        || p->item_animation <= 0)
        return TR_TICK_OK;
    rc = get_melee_hitbox(sim, p, it, frame_w, frame_h, &dont_attack, &rx, &ry, &rw, &rh);
    if (rc != TR_TICK_OK)
        return rc;
    if (dont_attack)
        return TR_TICK_OK;
    rc = tr_player_melee_emit_use_visuals(sim, p, it, rx, ry, rw, rh);
    if (rc != TR_TICK_OK)
        return rc;
    if (tr_item_sets_catching_tool(it->type)) {
        rc = tr_player_item_check_catch_critters(sim, p, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }
    if (it->type == 3183 || it->type == 4821) {
        rc = cut_tiles(sim, p, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->damage > 0) {
        /* UpdateMeleeHitCooldowns Player.cs 36804. */
        if (sim->world.my_player == p->who_am_i) {
            for (i = 0; i < TR_NPC_SLOTS; i++)
                p->melee_npc_hit_cooldown[i]--;
        }
        knock_back = get_weapon_knockback(sim, p, it);
        rc = cut_tiles(sim, p, it, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
        rc = melee_hit_npcs(sim, p, it, rx, ry, rw, rh, weapon_damage,
                            knock_back);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->hostile)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED MeleeHitPVP Player.cs:36671");
        rc = emit_hammush(sim, p, it, rx, ry, rw, rh, weapon_damage);
        if (rc != TR_TICK_OK)
            return rc;
    }
    (void)flag;
    return TR_TICK_OK;
}

static int vec2_rotate(tr_tick_vec2_t v, double radians, tr_tick_vec2_t *out)
{
    /* Utils.RotatedBy Utils.cs:966. center default 0. */
    float c = (float)cos(radians);
    float s = (float)sin(radians);

    out->x = v.x * c - v.y * s;
    out->y = v.x * s + v.y * c;
    return 0;
}

static int emit_mouth_particles(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                                int32_t ncolors, int drink, uint32_t square_site,
                                uint32_t dir_site, uint32_t color_site,
                                uint32_t scale_site)
{
    tr_tick_vec2_t mouth;
    tr_tick_vec2_t pos;
    tr_tick_vec2_t spin;
    tr_tick_vec2_t vel;
    tr_tick_vec2_t rotated;
    int32_t color_idx;
    double nd0;
    double nd1;
    double ndir;
    double nscale;
    double rot;
    int rc;
    const double pi = 3.14159265358979323846;

    if (p->full_rotation != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED mouth particles fullRotation Player.cs:2889");
    /* MouthPosition Player.cs 2884-2897. Wolf (type 52) overrides it with
     * DelegateMethods.Mount.WolfMouthPosition (DelegateMethods.cs 123-129,
     * wired at Mount.cs 1976): the spin is (direction * 22, gravDir * -6)
     * instead of the default (direction * 8, gravDir * -4); other mounts
     * fall through. MountedCenter Player.cs 2306. RotatedRelativePoint
     * identity when fullRotation 0. */
    {
        float hitbox;
        float spin_x;
        float spin_y;

        hitbox = 0.0f;
        if (p->mount.active)
            hitbox = (float)tr_mount_player_offset_hitbox(p);
        else if (p->portable_stool_info.is_in_use)
            hitbox = (float)(p->portable_stool_info.height_boost
                             - p->portable_stool_info.visual_y_offset);
        spin_x = (float)p->direction * 8.0f;
        spin_y = p->grav_dir * -4.0f;
        if (p->mount.active && p->mount.type == 52) {
            /* DelegateMethods.Mount.WolfMouthPosition DelegateMethods.cs 123. */
            spin_x = (float)p->direction * 22.0f;
            spin_y = p->grav_dir * -6.0f;
        }
        mouth.x = p->position.x + (float)(p->width / 2) + spin_x;
        mouth.y = p->position.y + 21.0f + hitbox + spin_y;
        if (p->sleeping.is_sleeping) {
            mouth.x += p->sleeping.visual_offset_of_bed_base.x
                * (float)p->direction;
            mouth.y += p->sleeping.visual_offset_of_bed_base.y * p->grav_dir
                + (float)p->sleeping.sleeping_index * p->grav_dir * -4.0f;
        }
        if (p->sitting.is_sitting) {
            mouth.x += (float)(p->sitting.sitting_index * p->direction * 8)
                + p->sitting.offset_for_seat.x * (float)p->direction;
            mouth.y += (float)p->sitting.sitting_index * p->grav_dir * -4.0f
                + -4.0f + p->sitting.offset_for_seat.y
                + p->sitting.offset_for_seat.y * p->grav_dir;
        }
    }
    /* NextVector2Square Utils.cs:760. NextFloatDirection Utils.cs:755. */
    nd0 = tr_rng_next_double(&sim->main_rand, square_site);
    nd1 = tr_rng_next_double(&sim->main_rand, square_site);
    pos.x = mouth.x + 8.0f * (float)nd0 - 4.0f;
    pos.y = mouth.y + 8.0f * (float)nd1 - 4.0f;
    ndir = tr_rng_next_double(&sim->main_rand, dir_site);
    color_idx = tr_rng_next_max(&sim->main_rand, ncolors, color_site);
    nscale = tr_rng_next_double(&sim->main_rand, scale_site);
    {
        float nfd = (float)ndir * 2.0f - 1.0f;
        float ang = ((float)pi / 5.0f) * nfd;

        if (drink) {
            spin.x = (float)p->direction * 0.1f;
            spin.y = (0.0f - p->grav_dir) * 0.1f;
            ang = -ang;
        } else {
            spin.x = (float)p->direction;
            spin.y = (0.0f - p->grav_dir) * 0.8f;
        }
        rot = (double)ang;
    }
    vec2_rotate(spin, rot, &rotated);
    vel.x = 1.3f * rotated.x;
    vel.y = 1.3f * rotated.y;
    {
        /* Dust.NewDustPerfect(pos, 284, vel, 0, color, 0.8 + 0.2 * f).fadeIn = 0
         * Player.cs:36408; Dust.cs 98-105. */
        int r = food_colors_row(type);
        int32_t ds = 6000;
        uint8_t cr = 255, cg = 255, cb = 255, ca = 255;
        (void)drink;
        if (r >= 0 && color_idx >= 0 && color_idx < k_food_colors[r].n) {
            cr = k_food_colors[r].c[color_idx][0];
            cg = k_food_colors[r].c[color_idx][1];
            cb = k_food_colors[r].c[color_idx][2];
            ca = k_food_colors[r].c[color_idx][3];
        }
        rc = tr_npc_dust_new(sim, pos.x, pos.y, 0, 0, 284, 0.0f, 0.0f, 0, cr, cg, cb, ca,
                             0.8f + 0.2f * (float)nscale, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", pos.x, pos.y));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vel.x, vel.y));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.0f));
    }
    return TR_TICK_OK;
}

int tr_player_item_emit_food_particles(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               const tr_tick_item_t *it)
{
    int32_t ncolors;

    /* ItemCheck_EmitFoodParticles Player.cs:36397. */
    if (p->item_animation < 1)
        return TR_TICK_OK;
    /* No color array (or an empty one): nothing, no RNG. Player.cs:36403. */
    if (!food_particle_colors(it->type, &ncolors) || ncolors == 0)
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 2, TR_PLAYER_FOOD_PARTICLE_SITE) == 0)
        return TR_TICK_OK;
    return emit_mouth_particles(sim, p, it->type, ncolors, 0, TR_PLAYER_FOOD_SQUARE_SITE,
                                TR_PLAYER_FOOD_DIR_SITE, TR_PLAYER_FOOD_COLOR_SITE,
                                TR_PLAYER_FOOD_SCALE_SITE);
}

static int32_t free_up_get_by_uuid(const tr_tick_sim_t *sim, int32_t owner, int32_t uuid)
{
    /* Projectile.GetByUUID Projectile.cs 16364-16373. */
    int32_t num;

    if (uuid < 0 || uuid >= 1000 || owner < 0 || owner >= 255)
        return -1;
    {
        /* The sim is the caller's own; the const is this reader's. */
        const int32_t *pid = tr_tick_proj_identity((tr_tick_sim_t *)sim, owner, uuid);
        if (!pid) {
            (void)tr_tick_sim_fail((tr_tick_sim_t *)sim, TR_TICK_ERR_UNIMPLEMENTED,
                                   "UNIMPLEMENTED projectileIdentity owner %d (rows 0 and 255 kept)", owner);
            return -1;
        }
        num = *pid;
    }
    if (num >= 0 && num < TR_TICK_SIM_PROJECTILE_CAP && num < sim->projectile_count
        && sim->projectiles[num].active)
        return num;
    return -1;
}

static int free_up_pets_and_minions(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    const tr_tick_item_t *it)
{
    int32_t i;
    int32_t n;
    int rc;
    uint32_t bits;
    float needed;
    float num = 0.0f;

    /* Player.FreeUpPetsAndMinions Player.cs 42452. */
    n = sim->projectile_count;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    if (n > 1000)
        n = 1000;
    if (tr_proj_sets_minion_sacrificable(it->shoot)) {
        bits = tr_item_sets_staff_minion_slots_required_bits(it->type);
        memcpy(&needed, &bits, sizeof(needed));
        int32_t list[1002];
        int32_t cnt = 0;
        int32_t j;
        int32_t k;
        int32_t num4 = 388;
        int32_t num5 = -1;
        float num3 = 0.0f;

        /* Player.cs 42458-42476: minions sorted by minionSlots (stable). */
        for (i = 0; i < n; i++) {
            const tr_tick_projectile_t *q = &sim->projectiles[i];
            if (!q->active || q->owner != p->who_am_i || !q->minion)
                continue;
            for (j = 0; j < cnt; j++) {
                if (sim->projectiles[list[j]].minion_slots > q->minion_slots) {
                    memmove(&list[j + 1], &list[j], (size_t)(cnt - j) * sizeof(list[0]));
                    list[j] = i;
                    cnt++;
                    break;
                }
            }
            if (j == cnt)
                list[cnt++] = i;
            num += q->minion_slots;
        }
        /* Player.cs 42482-42500: drop Stardust Dragon segments. */
        for (k = 0; k < cnt; k++) {
            int32_t type = sim->projectiles[list[k]].type;
            if (type == 626 || type == 627) {
                if (type == 627) {
                    int32_t nx = tr_f32_to_i32(sim->projectiles[list[k]].local_ai[1]);
                    if (nx < 0 || nx >= TR_TICK_SIM_PROJECTILE_CAP)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "FreeUpPetsAndMinions localAI[1] Player.cs:42490");
                    if (sim->projectiles[nx].type == 628)
                        num5 = list[k];
                }
                memmove(&list[k], &list[k + 1], (size_t)(cnt - k - 1) * sizeof(list[0]));
                cnt--;
                k--;
            }
        }
        if (num5 != -1) {
            /* Player.cs 42499-42502: the tail-adjacent body, then whatever its
             * ai[0] names (GetByUUID, -1 when gone). */
            list[cnt++] = num5;
            list[cnt++] = free_up_get_by_uuid(sim, sim->projectiles[num5].owner,
                                              tr_f32_to_i32(sim->projectiles[num5].ai[0]));
        }
        for (k = 0; k < cnt; k++) {
            tr_tick_projectile_t *q;
            int32_t type2;

            /* Player.cs 42506-42510 (with the TML epsilon). */
            if (!(num - num3 > (float)p->max_minions - needed + 0.00001f))
                break;
            if (list[k] < 0 || list[k] >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "FreeUpPetsAndMinions Main.projectile[-1] Player.cs:42514");
            q = &sim->projectiles[list[k]];
            type2 = q->type;
            if (type2 == num4 || tr_proj_sets_minion_cannot_be_freed(type2))
                continue;
            if (type2 == 388 && num4 == 387)
                num4 = 388;
            if (type2 == 387 && num4 == 388)
                num4 = 387;
            num3 += q->minion_slots;
            if (type2 == 626 || type2 == 627) {
                /* Player.cs 42524-42536: splice the freed body segment out. */
                int32_t by = free_up_get_by_uuid(sim, q->owner, tr_f32_to_i32(q->ai[0]));
                int32_t nx;

                if ((uint32_t)by < 1001u) {
                    if (by >= TR_TICK_SIM_PROJECTILE_CAP)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "FreeUpPetsAndMinions byUUID Player.cs:42527");
                    if (sim->projectiles[by].type != 625)
                        sim->projectiles[by].local_ai[1] = q->local_ai[1];
                    nx = tr_f32_to_i32(q->local_ai[1]);
                    if (nx < 0 || nx >= TR_TICK_SIM_PROJECTILE_CAP)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "FreeUpPetsAndMinions localAI[1] Player.cs:42532");
                    sim->projectiles[nx].ai[0] = q->ai[0];
                    sim->projectiles[nx].ai[1] = 1.0f;
                    sim->projectiles[nx].net_update = 1;
                }
            }
            rc = tr_projectile_kill(sim, q);
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* AchievementsHelper.HandleSpecialEvent is client-side. */
        return TR_TICK_OK;
    }
    for (i = 0; i < n; i++) {
        tr_tick_projectile_t *proj = &sim->projectiles[i];

        if (!proj->active || proj->owner != p->who_am_i)
            continue;
        if (proj->type == it->shoot
            || (it->shoot == 72 && (proj->type == 86 || proj->type == 87))
            || (it->type == 5131 && (proj->type == 881 || proj->type == 934))) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int smart_has_ammo_for(const tr_tick_player_t *p, int32_t i)
{
    /* Player.cs 14932-14937 / 14975-14980: any slot 57..0 with that ammo. */
    int32_t n;

    for (n = 57; n >= 0; n--) {
        if (p->inventory[n].ammo == p->inventory[i].use_ammo && p->inventory[n].stack > 0)
            return 1;
    }
    return 0;
}

static int smart_selected_is_torch(const tr_tick_player_t *p)
{
    int32_t ct = p->inventory[p->selected_item].create_tile;
    return ct >= 0 && tr_tile_sets_torch(ct);
}

static void smart_select_item(tr_tick_player_t *p, int32_t t)
{
    /* Player.SmartSelect_SelectItem Player.cs 15026-15032. */
    if (p->non_torch == -1)
        p->non_torch = p->selected_item;
    p->selected_item = t;
}

static int smart_select_pick_tool(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t tX,
                                  int32_t tY, int32_t strategy, int wet_tile)
{
    /* Player.SmartSelect_PickToolForStrategy Player.cs 14862-15024. */
    int32_t i;
    const tr_world_t *w = sim->ck ? &sim->ck->world : NULL;

    for (i = 0; i < 50; i++) {
        int32_t type = p->inventory[i].type;

        switch (strategy) {
        case 0:
            if (tr_item_sets_torches(type)) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            if (tr_item_sets_glowsticks(type))
                smart_select_item(p, i);
            break;
        case 1:
            if (p->inventory[i].hammer > 0) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 2:
            if (p->inventory[i].axe > 0) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 3:
            if (p->inventory[i].pick > 0) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 4:
            if (type != 930 && tr_item_sets_torches(type) && !tr_item_sets_water_torches(type)
                && !tr_item_sets_glowsticks(type)) {
                if (p->non_torch == -1)
                    p->non_torch = p->selected_item;
                if (!smart_selected_is_torch(p))
                    p->selected_item = i;
                break;
            }
            if (tr_item_sets_glowsticks(type) && wet_tile) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            if (type == 930 && wet_tile) {
                /* ItemLoader.NeedsAmmo is true for vanilla items. */
                if (smart_has_ammo_for(p, i)) {
                    smart_select_item(p, i);
                    return TR_TICK_OK;
                }
            } else if (tr_item_sets_water_torches(type)) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 5:
            if (tr_item_sets_torches(type)) {
                if (p->non_torch == -1)
                    p->non_torch = p->selected_item;
                if (!smart_selected_is_torch(p))
                    p->selected_item = i;
                break;
            }
            if (type == 930) {
                if (smart_has_ammo_for(p, i)) {
                    smart_select_item(p, i);
                    return TR_TICK_OK;
                }
                break;
            }
            if (type == 282 || type == 286 || type == 3002 || type == 3112 || type == 4776
                || tr_item_sets_glowsticks(type)) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 6: {
            int32_t want = -1;
            int32_t fx;

            if (!w || !wu_in_array(w, tX, tY))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "SmartSelect cannon Main.tile Player.cs 14998");
            fx = wu_frame_x(w, tX, tY) / 72;
            if (fx == 0)
                want = 929;
            else if (fx == 1)
                want = 1338;
            else if (fx == 2)
                want = 1345;
            if (type == want) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        }
        case 7:
            if (!w || !wu_in_array(w, tX, tY))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "SmartSelect extractinator Main.tile Player.cs 15012");
            if (wu_type(w, tX, tY) == 642)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED SmartSelect ChlorophyteExtractinator ItemTrader Player.cs:15013");
            if (tr_item_sets_extractinator_mode(type) >= 0) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        case 8:
            if (tr_item_sets_is_paint_scraper(type)) {
                smart_select_item(p, i);
                return TR_TICK_OK;
            }
            break;
        default:
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SmartSelect strategy %d",
                                    (int)strategy);
        }
    }
    return TR_TICK_OK;
}

static int item_check_inner(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    tr_tick_item_t *item2;
    int32_t draw_w = 0;
    int32_t draw_h = 0;
    int32_t weapon_damage;
    int can_use;
    int rc;
    int auto_reuse;
    int use_zero;
    float mount_offset;

    if (cced(p)) {
        p->channel = 0;
        p->item_animation = 0;
        p->item_animation_max = 0;
        return TR_TICK_OK;
    }
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:35562");
    item = &p->inventory[p->selected_item];
    mount_offset = 0.0f;
    if (p->mount.active) {
        if (!tr_mount_supported(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED HeightOffsetHitboxCenter mount type %d Player.cs:2241",
                                    (int)p->mount.type);
        mount_offset = (float)tr_mount_player_offset_hitbox(p);
    } else if (p->portable_stool_info.is_in_use) {
        mount_offset = (float)(p->portable_stool_info.height_boost
                               - p->portable_stool_info.visual_y_offset);
    }
    /* PlayerInput.ShouldFastUseItem is false on the dedicated step. */
    if (item->fishing_pole > 0) {
        int frc = tr_player_fishing_cursor_icon(sim, p, item);
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (item->type == 779 || item->type == 5134) {
        int32_t ai;
        int found = 0;

        /* Player.cs 35580. Cursor icon, no RNG. */
        for (ai = 54; ai < 58; ai++) {
            if (p->inventory[ai].ammo == item->use_ammo
                && p->inventory[ai].stack > 0) {
                p->cursor_item_icon_enabled = 1;
                p->cursor_item_icon_id = p->inventory[ai].type;
                p->cursor_item_icon_push = 10;
                found = 1;
                break;
            }
        }
        if (!found) {
            for (ai = 0; ai < 54; ai++) {
                if (p->inventory[ai].ammo == item->use_ammo
                    && p->inventory[ai].stack > 0) {
                    p->cursor_item_icon_enabled = 1;
                    p->cursor_item_icon_id = p->inventory[ai].type;
                    p->cursor_item_icon_push = 10;
                    break;
                }
            }
        }
    }

    /* DecrementItemAnimation Player.cs 35744. TML order. */
    if (p->item_animation > 0) {
        p->item_animation--;
        /* TryEndingFastUse is presentation. */
    }
    /* DecrementItemTime Player.cs 35756. */
    if (p->item_time > 0) {
        p->item_time--;
        if (p->item_time == 0 && p->who_am_i == sim->world.my_player
            && !p->just_dropped_an_item) {
            if (item->type == 65 || item->type == 724 || item->type == 989
                || item->type == 1226) {
                int32_t ei;
                int erc;

                /* EmitMaxManaEffect Player.cs 35755-35764. Sound is culled.
                 * The scale argument draws before NewDust's own RNG. */
                for (ei = 0; ei < 5; ei++) {
                    int32_t ds = 6000;
                    float sc = (float)tr_rng_next_range(&sim->main_rand, 20, 26, 35757u) * 0.1f;

                    erc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width,
                                          p->height, 45, 0.0f, 0.0f, 255, 0, 0, 0, 0, sc, &ds);
                    if (erc != TR_TICK_OK)
                        return erc;
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
                    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
                    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f));
                }
            }
        }
    }

    /* ReuseDelayAndAnimationStart Player.cs 35650. SmartSelectLookup
     * Player.cs 14802. tape-e3: selectedItem != 58, controlTorch 0,
     * Dpad/Circular radials unbound (SelectedItem -1), nonTorch -1. */
    if (p->item_animation == 0 && p->reuse_delay == 0
        && (!p->control_use_item || p->select_item_on_next_use)) {
        int32_t old_select;

        p->select_item_on_next_use = 0;
        old_select = p->selected_item;
        if (p->selected_item != 58) {
            if (p->mouse_interface)
                p->control_torch = 0;
            if (p->control_torch && p->item_animation == 0) {
                int32_t tX;
                int32_t tY;
                int32_t tool_strategy;
                int wet_tile;
                int32_t si;
                int32_t pick_range = -10;
                int32_t axe_range = -10;
                int32_t hammer_range = -10;
                int32_t cannon_range = -10;
                int32_t extract_range = -10;
                int32_t scraper_range = -10;
                int32_t num = 0;
                int32_t num2 = 0;
                int flag_s = 0;
                const tr_world_t *w;

                /* SmartSelectLookup Player.cs 14812; SmartSelect_GetToolStrategy
                 * Player.cs 15034-15093;
                 * SmartSelectGamepadPointer.SmartSelectLookup_GetTargetTile
                 * GameInput/SmartSelectGamepadPointer.cs 20-34, whose
                 * ShouldBeUsed (12-18) is false without a gamepad. */
                tX = (int32_t)(((float)sim->world.mouse_x
                                + sim->world.screen_position.x) / 16.0f);
                tY = (int32_t)(((float)sim->world.mouse_y
                                + sim->world.screen_position.y) / 16.0f);
                if (p->grav_dir == -1.0f)
                    tY = (int32_t)((sim->world.screen_position.y
                                    + (float)sim->world.screen_height
                                    - (float)sim->world.mouse_y) / 16.0f);
                if (p->position.x / 16.0f >= (float)tX)
                    num = (int32_t)(p->position.x / 16.0f) - tX;
                if ((p->position.x + (float)p->width) / 16.0f <= (float)tX)
                    num = tX - (int32_t)((p->position.x + (float)p->width)
                                         / 16.0f);
                if (p->position.y / 16.0f >= (float)tY)
                    num2 = (int32_t)(p->position.y / 16.0f) - tY;
                if ((p->position.y + (float)p->height) / 16.0f <= (float)tY)
                    num2 = tY - (int32_t)((p->position.y + (float)p->height)
                                          / 16.0f);
                /* SmartSelect_GetAvailableToolRanges Player.cs 15095-15122. */
                for (si = 0; si < 50; si++) {
                    if (p->inventory[si].pick > 0 && pick_range == -10)
                        pick_range = p->inventory[si].tile_boost;
                    if (p->inventory[si].axe > 0 && axe_range == -10)
                        axe_range = p->inventory[si].tile_boost;
                    if (p->inventory[si].hammer > 0 && hammer_range == -10)
                        hammer_range = p->inventory[si].tile_boost;
                    if ((p->inventory[si].type == 929
                         || p->inventory[si].type == 1338
                         || p->inventory[si].type == 1345)
                        && cannon_range == -10)
                        cannon_range = p->inventory[si].tile_boost;
                    if (tr_item_sets_is_paint_scraper(p->inventory[si].type)
                        && scraper_range == -10)
                        scraper_range = p->inventory[si].tile_boost;
                    if (tr_item_sets_extractinator_mode(p->inventory[si].type)
                        != -1 && extract_range == -10)
                        extract_range = p->inventory[si].tile_boost;
                }
                tool_strategy = 0;
                wet_tile = 0;
                w = sim->ck ? &sim->ck->world : NULL;
                if (w && wu_in_array(w, tX, tY))
                    wet_tile = wu_liq(w, tX, tY) > 0 ? 1 : 0;
                if (w && wu_in_array(w, tX, tY) && wu_active(w, tX, tY)) {
                    int32_t tt = (int32_t)wu_type(w, tX, tY);

                    if ((tt == 219 || tt == 642)
                        && num <= extract_range + sim->world.player_tile_range_x
                        && num2 <= extract_range + sim->world.player_tile_range_y) {
                        tool_strategy = 7;
                        flag_s = 1;
                    } else if (tt == 209
                               && num <= cannon_range + sim->world.player_tile_range_x
                               && num2 <= cannon_range + sim->world.player_tile_range_y) {
                        tool_strategy = 6;
                        flag_s = 1;
                    } else if (tr_tile_sets_main_tile_hammer(tt)
                               && num <= hammer_range + sim->world.player_tile_range_x
                               && num2 <= hammer_range + sim->world.player_tile_range_y) {
                        tool_strategy = 1;
                        flag_s = 1;
                    } else if (tr_tile_sets_main_tile_axe(tt)
                               && num <= axe_range + sim->world.player_tile_range_x
                               && num2 <= axe_range + sim->world.player_tile_range_y) {
                        tool_strategy = 2;
                        flag_s = 1;
                    } else if (tt == 184
                               && num <= scraper_range + sim->world.player_tile_range_x
                               && num2 <= scraper_range + sim->world.player_tile_range_y) {
                        tool_strategy = 8;
                        flag_s = 1;
                    } else if (num <= pick_range + sim->world.player_tile_range_x
                               && num2 <= pick_range + sim->world.player_tile_range_y) {
                        tool_strategy = 3;
                        flag_s = 1;
                    }
                } else if (wet_tile && p->wet) {
                    tool_strategy = 4;
                    flag_s = 1;
                }
                if (!flag_s && p->wet)
                    tool_strategy = 4;
                if (tool_strategy == 0 || tool_strategy == 4) {
                    float dx;
                    float dy;
                    float d;

                    dx = (float)sim->world.mouse_x + sim->world.screen_position.x
                        - (p->position.x + (float)(p->width / 2));
                    if (dx < 0.0f)
                        dx = -dx;
                    dy = (float)sim->world.mouse_y + sim->world.screen_position.y
                        - (p->position.y + (float)(p->height / 2));
                    if (dy < 0.0f)
                        dy = -dy;
                    dy *= 1.3f;
                    d = (float)sqrt((double)(dx * dx + dy * dy));
                    if (d > 200.0f)
                        tool_strategy = 5;
                }
                /* TileLoader.AutoSelect: no mod tiles. */
                rc = smart_select_pick_tool(sim, p, tX, tY, tool_strategy, wet_tile);
                if (rc != TR_TICK_OK)
                    return rc;
                p->last_smart_cursor_tool_strategy = tool_strategy;
            } else if (p->non_torch > -1 && p->item_animation == 0) {
                /* DpadRadial / CircularRadial SelectedItem are -1. Player.cs 14845-14849. */
                p->selected_item = p->non_torch;
                p->non_torch = -1;
                p->last_smart_cursor_tool_strategy = -1;
            }
        }
        if (p->selected_item != old_select) {
            item = &p->inventory[p->selected_item];
            p->release_use_item = 1;
            p->item_time = 0;
            p->item_time_max = 0;
        }
    }
    if (p->mount.active) {
        /* ItemCheck_HandleMount Player.cs 43301-43324. MountLoader.UseAbility is
         * empty without mods. Type 8 is the drill mount; other types return. */
        if (p->who_am_i == sim->world.my_player && p->grav_dir == -1.0f) {
            rc = tr_mount_dismount(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (p->mount.type == 8) {
            p->no_items = 1;
            if (p->control_use_item || p->control_use_tile) {
                p->channel = 1;
                memset(&p->channel_shot_cache, 0, sizeof(p->channel_shot_cache));
                if (p->release_use_item && p->release_use_tile
                    && p->who_am_i == sim->world.my_player && !p->mount.ability_active) {
                    /* Mount.UseAbility type 8, toggleOn (Mount.cs 2577-2595):
                     * the drill crosshair at the mouse. */
                    float num = sim->world.screen_position.x + (float)sim->world.mouse_x;
                    float num2 = sim->world.screen_position.y + (float)sim->world.mouse_y;
                    int32_t pslot;
                    rc = tr_projectile_new(sim, num, num2, 0.0f, 0.0f, 453, 0, 0.0f,
                                           p->who_am_i, num - p->position.x,
                                           num2 - p->position.y, 0.0f, &pslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    tr_projectile_apply_player_source_stats(sim, pslot, p);
                    p->mount.ability_active = 1;
                }
                p->release_use_item = 0;
                p->release_use_tile = 0;
            }
        }
    }
    weapon_damage = get_weapon_damage(sim, p, item);
    rc = can_auto_reuse(sim, p, item, &auto_reuse);
    if (rc != TR_TICK_OK)
        return rc;
    if (auto_reuse)
        p->release_use_item = 1;
    {
        int frc = tr_player_fishing_hack_hold_styles(sim, p, item);
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0) {
        /* Player.ApplyReuseDelay Player.cs 43203. */
        p->item_animation = p->reuse_delay;
        p->item_time = p->reuse_delay;
        p->reuse_delay = 0;
    }
    /* UpdatePlacementPreview Player.cs 36201. TileObject.CanPlace onlyCheck
     * is a no-op for tiles without TileObjectData.CustomPlace. */
    rc = tr_player_update_placement_preview(sim, p, item);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->item_animation == 0 && p->alt_function_use == 2)
        p->alt_function_use = 0;
    /* GolfHelper.IsPlayerHoldingClub GolfHelper.cs:286. gravDir -1 skips use. */
    if (p->control_use_item && p->release_use_item && p->item_animation == 0
        && item->use_style != 0
        && !(p->grav_dir == -1.0f && (item->type == 4039
                                      || (item->type >= 4092 && item->type <= 4094)
                                      || (item->type >= 4587 && item->type <= 4598)))) {
        if (p->alt_function_use == 1)
            p->alt_function_use = 2;
        if (item->shoot == 0)
            p->item_rotation = 0.0f;
        rc = check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->potion && can_use) {
            rc = tr_player_item_apply_potion_delay(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (item->mana > 0 && can_use && p->who_am_i == sim->world.my_player
            && item->buff_type != 0 && item->buff_time != 0) {
            rc = tr_player_item_add_buff(sim, p, item->buff_type,
                                         item->buff_time);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!(item->shoot > 0
              && tr_proj_sets_minion_targetting_feature(item->shoot)
              && p->alt_function_use == 2)) {
            rc = tr_player_item_apply_pet_buffs(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->who_am_i == sim->world.my_player && p->grav_dir == 1.0f
            && item->mount_type != -1) {
            int can_mount = 0;

            rc = tr_mount_can_mount(sim, p, item->mount_type, &can_mount);
            if (rc != TR_TICK_OK)
                return rc;
            if (can_mount) {
                rc = tr_mount_set(sim, p, item->mount_type, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (!(item->shoot > 0
              && tr_proj_sets_minion_targetting_feature(item->shoot)
              && p->alt_function_use == 2)
            && can_use && p->who_am_i == sim->world.my_player
            && item->shoot >= 0
            && (tr_proj_sets_light_pet(item->shoot)
                || tr_proj_sets_main_proj_pet(item->shoot))) {
            rc = free_up_pets_and_minions(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (can_use) {
            rc = start_actual_use(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* Player.cs:35715-35720: the drill mount channels on either button. */
    if (!(p->control_use_item
          || (p->mount.active && p->mount.type == 8 && p->control_use_tile)))
        p->channel = 0;
    item2 = (p->item_animation > 0) ? &p->last_visualized_selected_item : item;
    /* Item.GetDrawHitbox(item2.type) Player.cs 35723; Empty under dedServ. */
    rc = tr_item_get_draw_hitbox(sim, item2->type, &draw_w, &draw_h);
    if (rc != TR_TICK_OK)
        return rc;
    p->composite_front_arm.enabled = 0;
    p->composite_back_arm.enabled = 0;
    if (p->item_animation > 0) {
        if (item->mana > 0) {
            rc = tr_player_item_apply_mana_regen_delay(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.ded_serv) {
            p->item_height = item->height;
            p->item_width = item->width;
        } else {
            p->item_height = draw_h;
            p->item_width = draw_w;
        }
    }
    /* ReleaseUseItem Player.cs 35752. */
    p->release_use_item = p->control_use_item ? 0 : 1;
    if (p->item_animation > 0) {
        rc = tr_player_apply_use_style(sim, p, item2, draw_w, draw_h, mount_offset);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        /* ItemCheck_ApplyHoldStyle Player.cs 41479. */
        rc = tr_player_apply_hold_style(sim, p, item2, draw_w, draw_h, mount_offset);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!p->just_dropped_an_item) {
        rc = emit_held_item_light(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_item_emit_food_particles(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_item_emit_drink_particles(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        rc = owner_only_code(sim, p, item, weapon_damage, draw_w, draw_h);
        if (rc != TR_TICK_OK)
            return rc;
        /* Player.cs 35783: one ItemTimeIsZero && itemAnimation > 0 test
         * guards the hairDye, heal, buff and 678 arms, so an earlier arm's
         * ApplyItemTime does not skip a later one (Bottled Honey heals and
         * adds Honey). */
        use_zero = p->item_time == 0 && p->item_animation > 0;
        if (item->hair_dye >= 0 && use_zero) {
            tr_player_item_apply_item_time(item, p);
            if (p->who_am_i == sim->world.my_player)
                p->hair_dye = item->hair_dye;
        }
        if ((item->heal_life > 0 || item->heal_mana > 0) && use_zero) {
            rc = tr_player_item_apply_life_and_or_mana(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_item_apply_item_time(item, p);
        }
        if (item->buff_type > 0 && use_zero) {
            if (p->who_am_i == sim->world.my_player
                && item->buff_type != 90 && item->buff_type != 27) {
                rc = tr_player_item_add_buff(sim, p, item->buff_type,
                                             item->buff_time);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            tr_player_item_apply_item_time(item, p);
        }
        if (item->type == 678 && use_zero) {
            rc = tr_player_item_red_potion(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (item->type == 50 || item->type == 3124
            || item->type == 3199 || item->type == 5358 || item->type == 4263
            || item->type == 5360 || item->type == 4819 || item->type == 5361
            || item->type == 5359 || item->type == 2350 || item->type == 4870
            || item->type == 2351 || item->type == 2756) {
            rc = tr_player_item_check_recall(sim, p, p->who_am_i, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->who_am_i == sim->world.my_player) {
            if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                || (!item_is_air(item)
                    && item_not_same(item, &p->last_visualized_selected_item)))
                p->last_visualized_selected_item = *item;
            if (!p->dont_consume_wand && p->item_time_max != 0
                && p->item_time == p->item_time_max && item->tile_wand > 0) {
                int32_t wi;
                int32_t wand = item->tile_wand;

                for (wi = 0; wi < 58; wi++) {
                    if (wand == p->inventory[wi].type
                        && p->inventory[wi].stack > 0) {
                        p->inventory[wi].stack--;
                        if (p->inventory[wi].stack <= 0)
                            tr_item_construct_new(&p->inventory[wi]);
                        break;
                    }
                }
            }
            rc = tr_player_item_consume_stack(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            p->last_visualized_selected_item = *item;
        }
        if (item->stack <= 0 && p->item_animation == 0)
            tr_item_construct_new(item);
        if (p->selected_item == 58 && p->item_animation != 0)
            sim->world.mouse_item = *item;
    }
    if (p->item_animation == 0)
        p->just_dropped_an_item = 0;
    return TR_TICK_OK;
}

int tr_tick_player_item_check(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.ItemCheck Player.cs 35545. PlayerLoader.PreItemCheck is true. */
    return item_check_inner(sim, p);
}

void tr_player_item_check_sim_reset(void)
{
    /* Per-load state (tr_player_sim_reset). */
    s_release_slot = -1;
}
