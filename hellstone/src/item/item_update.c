/* Exact port of Item.UpdateItem and the callees that phase reaches.
 * Census: out/cs/tick/census-v1/phases.json name=item, Main.cs 15402-15417.
 * Body: Item.UpdateItem Item.cs 49300-49473. MoveInWorld 49616-49868.
 * CombineWithNearbyItems 49973-50035. CheckLavaDeath 49552-49614.
 * DespawnIfMeetingConditions 49475-49522.
 */

#include "terraria/item/item.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

enum { TR_ITEM_MAX = 400 };

static int item_type_ok(int32_t type)
{
    return type >= 0 && type < TR_ITEM_DEFAULTS_COUNT;
}

static int visual_uses_rand(int32_t type)
{
    /* Item.cs 50051-50123, 50370-50387. Type 183 only calls Lighting.AddLight
     * (presentation; netMode 0 still hits a possibly-null engine). No rand. */
    if (type == 5043 || type == 3191 || type == 520 || type == 3454
        || type == 521 || type == 3455 || type == 547 || type == 3453
        || type == 548 || type == 575 || type == 549 || type == 58
        || type == 1734 || type == 1867 || type == 184 || type == 1735
        || type == 1868 || type == 4143 || type == 522 || type == 1332
        || type == 501 || type == 75)
        return 1;
    if (tr_item_sets_boss_bag(type))
        return 1;
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs 2661. GameModeData is unbound; classic
     * fixtures have getGoodWorld false and override null (loaded 0). */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static void set_defaults_zero(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Item.SetDefaults(0) Item.cs 48324. ResetStats does not clear width,
     * height, position, or velocity (Item.cs 48571-48703). type==0 skips
     * SetDefaults1. */
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2)
        it->player_index_the_item_is_reserved_for = 255;
    else
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    it->tooltip_context = -1;
    it->bestiary_notes = -1;
    it->name_override = -1;
    it->sentry = 0;
    it->has_vanity_effects = 0;
    it->dd2_summon = 0;
    it->shop_special_currency = -1;
    it->shop_custom_price = 0;
    it->expert = 0;
    it->master = 0;
    it->expert_only = 0;
    it->master_only = 0;
    it->instanced = 0;
    it->quest_item = 0;
    it->fishing_pole = 0;
    it->bait = 0;
    it->hair_dye = -1;
    it->make_npc = 0;
    it->dye = 0;
    it->paint = 0;
    it->paint_coating = 0;
    it->tile_wand = -1;
    it->not_ammo = 0;
    it->net_id = 0;
    it->prefix = 0;
    it->crit = 0;
    it->mech = 0;
    it->flame = 0;
    it->reuse_delay = 0;
    it->place_style = 0;
    it->buff_time = 0;
    it->buff_type = 0;
    it->mount_type = -1;
    it->cart_track = 0;
    it->material = 0;
    it->no_wet = 0;
    it->vanity = 0;
    it->mana = 0;
    it->wet = 0;
    it->wet_count = 0;
    it->lava_wet = 0;
    it->channel = 0;
    it->mana_increase = 0;
    it->time_since_the_item_has_been_reserved_for_someone = 0;
    it->no_melee = 0;
    it->no_use_graphic = 0;
    it->life_regen = 0;
    it->shoot_speed = 0.0f;
    it->active = 0;
    it->alpha = 0;
    it->ammo = 0;
    it->use_ammo = 0;
    it->auto_reuse = 0;
    it->accessory = 0;
    it->axe = 0;
    it->heal_mana = 0;
    it->body_slot = -1;
    it->leg_slot = -1;
    it->head_slot = -1;
    it->potion = 0;
    it->color.r = 0;
    it->color.g = 0;
    it->color.b = 0;
    it->color.a = 0;
    it->glow_mask = -1;
    it->consumable = 0;
    it->chlorophyte_extractinator_consumable = 0;
    it->create_tile = -1;
    it->create_wall = -1;
    it->damage = -1;
    it->defense = 0;
    it->hammer = 0;
    it->heal_life = 0;
    it->hold_style = 0;
    it->knock_back = 0.0f;
    it->max_stack = 1;
    it->pick = 0;
    it->rare = 0;
    it->scale = 1.0f;
    it->shoot = 0;
    it->stack = 0;
    it->tile_boost = 0;
    it->use_style = 0;
    it->use_time = 100;
    it->use_animation = 100;
    it->value = 0;
    it->use_turn = 0;
    it->buy = 0;
    it->hand_on_slot = -1;
    it->hand_off_slot = -1;
    it->back_slot = -1;
    it->front_slot = -1;
    it->shoe_slot = -1;
    it->waist_slot = -1;
    it->wing_slot = -1;
    it->shield_slot = -1;
    it->neck_slot = -1;
    it->face_slot = -1;
    it->balloon_slot = -1;
    it->beard_slot = -1;
    it->unique_stack = 0;
    it->favorited = 0;
    it->shoots_every_use = 0;
    it->type = 0;
    it->armor_penetration = 0;
    it->current_use_animation_compensation = 0;
}

static void init_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int combine_with_nearby(tr_tick_sim_t *sim, int32_t my)
{
    tr_tick_item_t *it = &sim->items[my];
    int32_t i;
    int32_t n;
    int32_t num2;
    n = sim->item_count;
    if (n > TR_ITEM_MAX)
        n = TR_ITEM_MAX;
    if (!tr_item_can_combine_stack_in_world(it) || it->stack >= it->max_stack)
        return TR_TICK_OK;
    for (i = my + 1; i < n; i++) {
        tr_tick_item_t *other = &sim->items[i];
        float num;
        int32_t transfer;
        if (!other->active || other->type != it->type
            || other->shimmered != it->shimmered || other->stack <= 0
            || other->player_index_the_item_is_reserved_for
               != it->player_index_the_item_is_reserved_for)
            continue;
        num = fabsf(it->position.x + (float)(it->width / 2)
                    - (other->position.x + (float)(other->width / 2)))
            + fabsf(it->position.y + (float)(it->height / 2)
                    - (other->position.y + (float)(other->height / 2)));
        num2 = 30;
        /* Item.cs 49985-50001 */
        if ((double)sim->world.item_number_of_new_items > 40.0)
            num2 *= 2;
        if ((double)sim->world.item_number_of_new_items > 80.0)
            num2 *= 2;
        if ((double)sim->world.item_number_of_new_items > 120.0)
            num2 *= 2;
        if ((double)sim->world.item_number_of_new_items > 160.0)
            num2 *= 2;
        if ((double)sim->world.item_number_of_new_items > 200.0)
            num2 *= 2;
        if ((double)sim->world.item_number_of_new_items > 240.0)
            num2 *= 2;
        if (!(num < (float)num2))
            continue;
        /* ItemLoader.CanStack: prefix mismatch fails. Item.cs 1522. */
        if (it->prefix != other->prefix)
            continue;
        it->position.x = (it->position.x + other->position.x) / 2.0f;
        it->position.y = (it->position.y + other->position.y) / 2.0f;
        it->velocity.x = (it->velocity.x + other->velocity.x) / 2.0f;
        it->velocity.y = (it->velocity.y + other->velocity.y) / 2.0f;
        transfer = other->stack;
        if (transfer > it->max_stack - it->stack)
            transfer = it->max_stack - it->stack;
        if (other->favorited && !(transfer < other->stack)) {
            it->favorited = 1;
            other->favorited = 0;
        }
        if (it->shop_custom_price != other->shop_custom_price)
            it->shop_custom_price = 0;
        it->stack += transfer;
        other->stack -= transfer;
        if (other->stack <= 0) {
            set_defaults_zero(sim, other);
        }
    }
    return TR_TICK_OK;
}

int tr_item_try_combining_into_nearby(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it;
    int flag = 1;

    if (!sim || i < 0 || i >= TR_TICK_SIM_ITEM_CAP)
        return TR_TICK_ERR_ARG;
    it = &sim->items[i];
    /* Item.cs 49524-49536 */
    if (tr_item_is_a_coin(it->type))
        flag = 0;
    if (tr_item_sets_nebula_pickup(it->type))
        flag = 0;
    if (it->player_index_the_item_is_reserved_for == sim->world.my_player && flag)
        return combine_with_nearby(sim, i);
    return TR_TICK_OK;
}

static int check_lava_death(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    /* Item.cs 49552-49614 */
    if (it->type == 267) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.CheckLavaDeath type 267 Item.cs:49554");
    }
    if (it->player_index_the_item_is_reserved_for == sim->world.my_player
        && it->rare == 0 && it->type >= 0
        && !tr_item_sets_is_lava_immune_regardless_of_rarity(it->type)) {
        it->active = 0;
        it->type = 0;
        it->stack = 0;
    }
    return TR_TICK_OK;
}

static int despawn_if(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    /* Item.cs 49475-49521. Dust/gore consume Main.rand. */
    if (it->type == 75 && sim->world.day_time && !sim->world.remix_world
        && !it->shimmered && !it->being_grabbed) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.DespawnIfMeetingConditions type 75 Item.cs:49477");
    }
    if (it->type == 4143 && it->time_since_item_spawned > 300) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.DespawnIfMeetingConditions type 4143 Item.cs:49493");
    }
    if (it->type == 3822) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.DespawnIfMeetingConditions type 3822 Item.cs:49505");
    }
    return TR_TICK_OK;
}

static int monsters_special(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    /* Item.cs 49871-49882. Copper slime conversion. */
    if (it->type == 89 || it->type == 3507) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.GetPickedUpByMonsters_Special Item.cs:49876");
    }
    return TR_TICK_OK;
}

static int monsters_money(tr_tick_sim_t *sim, int32_t i)
{
    int32_t j;
    int32_t n;
    (void)i;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (j = 0; j < n; j++) {
        if (sim->npcs[j].active) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Item.GetPickedUpByMonsters_Money Item.cs:49902");
        }
    }
    return TR_TICK_OK;
}

enum { TR_ITEM_EDGE_CAP = 64 };

static tr_ck_value_t g_edge_pts[TR_ITEM_EDGE_CAP];

static tr_ck_value_t *conveyor_list(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

/* Dust.NewDust off-screen cull returns 6000 without RNG (Dust.cs 164).
 * MoveInWorld still writes Main.dust[6000]. Item.cs 49701-49835. */
static int splash_dummy_dust(tr_tick_sim_t *sim, int loops, float dy,
                             int scale_assign, float scale_value)
{
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int i;

    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for splash Item.cs 49740");
    dusts = ck_named(&sim->ck->bin_section[3], "Main.dust");
    if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        || dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] missing for splash Item.cs 49740");
    slot = &dusts->u.seq.items[6000];
    for (i = 0; i < loops; i++) {
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.y -= dy;
            f->u.vec2.x *= 2.5f;
        }
        f = ck_obj_field(slot, "scale");
        if (f && f->kind == TR_CK_KIND_F32) {
            if (scale_assign)
                f->u.f32 = scale_value;
            else
                f->u.f32 *= scale_value;
        }
        f = ck_obj_field(slot, "alpha");
        if (f && f->kind == TR_CK_KIND_I32)
            f->u.i32 = 100;
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    return TR_TICK_OK;
}

static int splash_enter_or_leave(tr_tick_sim_t *sim, const tr_tick_item_t *it,
                                 int lava_flag, int leaving)
{
    /* Item.cs 49701-49835. SoundEngine is skipped under dedServ. Shimmer
     * draws Main.rand.Next(6) after the culled NewDust. */
    int use_lava;

    use_lava = leaving ? (it->lava_wet ? 1 : 0) : lava_flag;
    if (use_lava)
        return splash_dummy_dust(sim, 5, 1.5f, 1, 1.3f);
    if (it->shimmer_wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.MoveInWorld shimmer splash Item.cs:49702");
    }
    if (it->honey_wet)
        return splash_dummy_dust(sim, 5, 1.0f, 1, 1.3f);
    return splash_dummy_dust(sim, 10, 4.0f, 0, 0.8f);
}

static int step_conveyor_belt(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Collision.StepConveyorBelt Collision.cs 2823. Hitbox.Inflate is a
     * property copy and does not mutate the item. GetEntityEdgeTiles
     * Collision.cs 2782 with left=false, right=false fills the cache. */
    int32_t num, num2, num3, num4, num5, num6, i, n;
    tr_ck_value_t *list;
    tr_world_t *w;

    num = tr_f32_to_i32(it->position.x);
    num2 = tr_f32_to_i32(it->position.y);
    num3 = tr_f32_to_i32(it->position.x + (float)it->width);
    num4 = tr_f32_to_i32(it->position.y + (float)it->height);
    if (num % 16 == 0)
        num--;
    if (num2 % 16 == 0)
        num2--;
    if (num3 % 16 == 0)
        num3++;
    if (num4 % 16 == 0)
        num4++;
    num5 = num3 / 16 - num / 16;
    num6 = num4 / 16 - num2 / 16;
    num /= 16;
    num2 /= 16;
    n = 0;
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_ITEM_EDGE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Collision.GetEntityEdgeTiles overflow Collision.cs:2782");
        }
        g_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_edge_pts[n].n = 0;
        g_edge_pts[n].u.point.x = i;
        g_edge_pts[n].u.point.y = num2;
        n++;
        g_edge_pts[n].kind = TR_CK_KIND_POINT;
        g_edge_pts[n].n = 0;
        g_edge_pts[n].u.point.x = i;
        g_edge_pts[n].u.point.y = num2 + num6;
        n++;
    }
    list = conveyor_list(sim);
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Collision._cacheForConveyorBelts");
    }
    list->n = n;
    list->u.seq.items = g_edge_pts;
    sim->world.collision_cache_for_conveyor_belts = n;

    w = &sim->ck->world;
    for (i = 0; i < n; i++) {
        int32_t tx = g_edge_pts[i].u.point.x;
        int32_t ty = g_edge_pts[i].u.point.y;
        size_t id;
        uint16_t type;
        if (tx < 0 || ty < 0 || tx >= w->width || ty >= w->height)
            continue;
        id = tr_tile_id(w, tx, ty);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            continue;
        type = w->tile_type[id];
        if (tr_tile_sets_conveyor_direction((int32_t)type) != 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Collision.StepConveyorBelt Collision.cs:2823");
        }
    }
    return TR_TICK_OK;
}

static int move_in_world(tr_tick_sim_t *sim, float gravity, float max_fall,
                         tr_tick_vec2_t *wet_velocity, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t clipped;
    tr_vec4_t slope;
    int lava;
    int wet_now;
    int rc;

    REQ(sim->ck && sim->ck->world_owned && sim->ck->world.tile_type,
        "tick world tiles missing");
    if (it->shimmered) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.MoveInWorld shimmered Item.cs:49631");
    }
    if (tr_item_sets_item_no_gravity(it->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.MoveInWorld ItemNoGravity Item.cs:49620");
    }
    /* Item.cs 49674-49680 */
    it->velocity.y += gravity;
    if (it->velocity.y > max_fall)
        it->velocity.y = max_fall;
    it->velocity.x *= 0.95f;
    if ((double)it->velocity.x < 0.1 && (double)it->velocity.x > -0.1)
        it->velocity.x = 0.0f;

    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    lava = tr_collision_lava_collision(&ctx, pos, it->width, it->height);
    if (lava)
        it->lava_wet = 1;
    init_collision_ctx(sim, &ctx);
    wet_now = tr_collision_wet_collision(&ctx, pos, it->width, it->height);
    if (ctx.honey)
        it->honey_wet = 1;
    if (ctx.shimmer)
        it->shimmer_wet = 1;
    if (wet_now) {
        if (!it->wet) {
            /* Item.cs 49697-49766. NewDust culls off-screen and returns
             * 6000; the dummy-slot writes still land in collections. */
            if (it->wet_count == 0) {
                it->wet_count = 20;
                rc = splash_enter_or_leave(sim, it, lava, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            it->wet = 1;
        }
    } else if (it->wet) {
        it->wet = 0;
        if (it->wet_count == 0) {
            it->wet_count = 20;
            rc = splash_enter_or_leave(sim, it, lava, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!it->wet) {
        it->lava_wet = 0;
        it->honey_wet = 0;
        it->shimmer_wet = 0;
    }
    if (it->wet_count > 0)
        it->wet_count = (uint8_t)(it->wet_count - 1u);

    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    if (it->wet) {
        tr_vec2_t before = vel;
        clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height,
                                              0, 0, 1);
        if (clipped.x != before.x)
            wet_velocity->x = clipped.x;
        if (clipped.y != before.y)
            wet_velocity->y = clipped.y;
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    } else {
        clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height,
                                              0, 0, 1);
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    }
    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    slope = tr_collision_slope_collision(&ctx, pos, vel, it->width, it->height,
                                         gravity, 0);
    it->position.x = slope.x;
    it->position.y = slope.y;
    it->velocity.x = slope.z;
    it->velocity.y = slope.w;
    return step_conveyor_belt(sim, it);
}

static int update_item(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it;
    float gravity;
    float max_fall;
    tr_tick_vec2_t wet_velocity;
    int rc;

    REQ(i >= 0 && i < TR_ITEM_MAX, "item slot out of range");
    REQ(i < sim->item_count, "item slot past pool");
    it = &sim->items[i];
    it->who_am_i = i;
    /* Item.cs 49303-49310 */
    if (sim->world.time_item_slot_cannot_be_reused_for[i] > 0) {
        if (sim->world.net_mode == 2) {
            sim->world.time_item_slot_cannot_be_reused_for[i]--;
            return TR_TICK_OK;
        }
        sim->world.time_item_slot_cannot_be_reused_for[i] = 0;
    }
    if (!it->active)
        return TR_TICK_OK;
    if (!item_type_ok(it->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.UpdateItem unknown type Item.cs:49300");
    }
    if (it->instanced) {
        if (sim->world.net_mode == 2) {
            it->active = 0;
            return TR_TICK_OK;
        }
        it->keep_time = 6000;
        it->own_time = 0;
        it->no_grab_delay = 0;
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    }
    if (sim->world.net_mode == 0)
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    if (sim->world.net_mode == 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.UpdateItem netMode 1 Item.cs:49332");
    }

    gravity = 0.1f;
    max_fall = 7.0f;
    wet_velocity.x = it->velocity.x * 0.5f;
    wet_velocity.y = it->velocity.y * 0.5f;
    if (it->shimmer_wet) {
        gravity = 0.065f;
        max_fall = 4.0f;
        wet_velocity.x = it->velocity.x * 0.375f;
        wet_velocity.y = it->velocity.y * 0.375f;
    } else if (it->honey_wet) {
        gravity = 0.05f;
        max_fall = 3.0f;
        wet_velocity.x = it->velocity.x * 0.25f;
        wet_velocity.y = it->velocity.y * 0.25f;
    } else if (it->wet) {
        gravity = 0.08f;
        max_fall = 5.0f;
    }
    if (it->own_time > 0)
        it->own_time--;
    else
        it->own_ignore = -1;
    if (it->keep_time > 0)
        it->keep_time--;

    if (!it->being_grabbed) {
        if (it->shimmered) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Item.UpdateItem shimmered Item.cs:49367");
        }
        if (it->shimmer_wet && !it->shimmered) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Item.Shimmering Item.cs:49419");
        }
        if (it->shimmer_time > 0.0f) {
            it->shimmer_time -= 0.01f;
            if (it->shimmer_time < 0.0f)
                it->shimmer_time = 0.0f;
        }
        if (it->shimmer_time == 0.0f) {
            rc = tr_item_try_combining_into_nearby(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (it->time_left_in_which_the_item_cannot_be_taken_by_enemies > 0)
            it->time_left_in_which_the_item_cannot_be_taken_by_enemies--;
        if (it->time_left_in_which_the_item_cannot_be_taken_by_enemies == 0
            && sim->world.net_mode != 2
            && it->player_index_the_item_is_reserved_for == sim->world.my_player) {
            rc = monsters_special(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
            if (expert_mode(sim) && tr_item_is_a_coin(it->type)) {
                rc = monsters_money(sim, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        rc = move_in_world(sim, gravity, max_fall, &wet_velocity, i);
        if (rc != TR_TICK_OK)
            return rc;
        if (it->lava_wet) {
            rc = check_lava_death(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = despawn_if(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        it->being_grabbed = 0;
    }

    if (visual_uses_rand(it->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.UpdateItem_VisualEffects Item.cs:50049");
    }
    /* Item.cs 50370 type 183 calls Lighting.AddLight. Main.cs 5917 skips
     * Lighting.Initialize on dedServ. Tape identity is dedServ + netMode 0,
     * so Lighting.cs 181 dereferences a null _activeEngine. ignoreErrors
     * (Main.cs 15406) replaces the slot with new Item(). Isolated step
     * inits the engine and keeps the item. */
    if (sim->lighting_engine_null && !sim->world.game_paused
        && sim->world.net_mode != 2 && it->type == 183) {
        tr_item_construct_new(it);
        return TR_TICK_OK;
    }
    /* Other Lighting-only visual branches are presentation; skipped. */
    if (it->time_since_item_spawned < 2147483547) {
        int32_t decay = tr_item_sets_item_spawn_decay_speed(it->type);
        it->time_since_item_spawned += decay;
    }
    if (sim->world.net_mode == 2
        && it->player_index_the_item_is_reserved_for != sim->world.my_player) {
        it->time_since_the_item_has_been_reserved_for_someone++;
        if (it->time_since_the_item_has_been_reserved_for_someone >= 300) {
            it->time_since_the_item_has_been_reserved_for_someone = 0;
            it->player_index_the_item_is_reserved_for = 255;
        }
    }
    if (it->wet) {
        it->position.x += wet_velocity.x;
        it->position.y += wet_velocity.y;
    } else {
        it->position.x += it->velocity.x;
        it->position.y += it->velocity.y;
    }
    if (it->no_grab_delay > 0)
        it->no_grab_delay--;
    return TR_TICK_OK;
}

int tr_tick_phase_item(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_ITEM_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "item slot %d", (int)slot);
    if (slot >= sim->item_count)
        return TR_TICK_OK;
    return update_item(sim, slot);
}
