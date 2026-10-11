/* Exact port of Item.UpdateItem and the callees that phase reaches.
 * Census: out/cs/tick/census-v1/phases.json name=item, Main.cs 15402-15417.
 * Body: Item.UpdateItem Item.cs 49300-49473. MoveInWorld 49616-49868.
 * CombineWithNearbyItems 49973-50035. CheckLavaDeath 49552-49614.
 * DespawnIfMeetingConditions 49475-49522.
 * Liquid detect, wet clip, lava death, and Shimmering live in item_liquids.c.
 */

#include "terraria/item/item.h"
#include "terraria/dust_cull.h"
#include "terraria/npc/combat.h"
#include "terraria/world/coin_revenge.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/recipes.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"
#include "terraria/player/player.h"
#include "terraria/npc/npc.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)
#endif

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

static int rect_intersects(int32_t x1, int32_t y1, int32_t w1, int32_t h1,
                           int32_t x2, int32_t y2, int32_t w2, int32_t h2);
static int money_ping(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float px, float py);
static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type);
static tr_ck_value_t *dust_dummy(tr_tick_sim_t *sim);
static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name);
static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y);
static int aabb_v_line2(float ax, float ay, float aw, float ah,
                        float x0, float y0, float x1, float y1);
static int i32_sign(int32_t v);
static int tile_shimmer_liquid(const tr_world_t *w, int32_t x, int32_t y);
static int item_shimmering(tr_tick_sim_t *sim, tr_tick_item_t *it);

enum { TR_ITEM_MAX = 400 };

static int item_type_ok(int32_t type)
{
    return type >= 0 && type < TR_ITEM_DEFAULTS_COUNT;
}

#define LV_CX (it->position.x + (float)(it->width / 2))
#define LV_CY (it->position.y + (float)(it->height / 2))
#define LV_I_HALF ((int32_t)((it->position.x + (float)(it->width / 2)) / 16.0f))
#define LV_J_HALF ((int32_t)((it->position.y + (float)(it->height / 2)) / 16.0f))
#define LV_I_WIDTH ((int32_t)((it->position.x + (float)it->width) / 16.0f))
#define LV_ADD(i, j, r, g, b) do { rc = tr_light_add(sim, (i), (j), (r), (g), (b)); if (rc != TR_TICK_OK) return rc; } while (0)
#define LV_ADD_POS(r, g, b) do { rc = tr_light_add_pos(sim, LV_CX, LV_CY, (r), (g), (b)); if (rc != TR_TICK_OK) return rc; } while (0)
/* Lighting.AddLight(Vector2, int torchID) Lighting.cs:156-160: (int)X / 16. */
#define LV_ADD_TORCH_POS(t) do { float lr_, lg_, lb_; tr_light_torch_color(sim, (t), &lr_, &lg_, &lb_); \
        rc = tr_light_add(sim, (int32_t)LV_CX / 16, (int32_t)LV_CY / 16, lr_, lg_, lb_); if (rc != TR_TICK_OK) return rc; } while (0)
#define LV_UNIMP(m) return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "UNIMPLEMENTED " m)
static int fallen_star_visual(tr_tick_sim_t *sim, tr_tick_item_t *it);
static int pixie_dust_visual(tr_tick_sim_t *sim, tr_tick_item_t *it);
#include "item_visual.inc"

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
    int32_t num2;
    if (!tr_item_can_combine_stack_in_world(it) || it->stack >= it->max_stack)
        return TR_TICK_OK;
    /* Item.cs 49978: for (i = myItemIndex + 1; i < 400; i++). */
    for (i = my + 1; i < TR_ITEM_MAX; i++) {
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
            /* Item.cs 50024-50027: SetDefaults() then active = false. */
            set_defaults_zero(sim, other);
            other->active = 0;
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

static int despawn_if(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    int k;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;

    /* Item.cs 49475-49521. NewDust culls off-screen. Gore.NewGore runs. */
    if (it->type == 75 && sim->world.day_time && !sim->world.remix_world
        && !it->shimmered && !it->being_grabbed) {
        /* Dust.NewDust(position, w, h, 15, velocity, 150, default, 1.2f)
         * x10, Item.cs 49477-49479 (live on screen in full mode). */
        for (k = 0; k < 10; k++) {
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, it->position.x, it->position.y, it->width, it->height, 15,
                                 it->velocity.x, it->velocity.y, 150, 0, 0, 0, 0, 1.2f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 3; k++) {
            int32_t gtype = tr_rng_next_range(&sim->main_rand, 16, 18, 49483u);
            rc = gore_new(sim, it->position.x, it->position.y,
                          it->velocity.x, it->velocity.y, gtype);
            if (rc != TR_TICK_OK)
                return rc;
        }
        it->active = 0;
        it->type = 0;
        it->stack = 0;
    }
    if (it->type == 4143 && it->time_since_item_spawned > 300) {
        rc = tr_dust_require_culled_near(sim, it->position.x, it->position.y,
                                         it->width, it->height, 64, "Item.cs:49495");
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 20; k++) {
            /* Color.Lerp argument is evaluated before the culled NewDust. */
            (void)tr_rng_next_double(&sim->main_rand, 49495u);
        }
        it->active = 0;
        it->type = 0;
        it->stack = 0;
    }
    if (it->type == 3822 && !sim->world.dd2_event_ongoing) {
        int32_t num = tr_rng_next_range(&sim->main_rand, 18, 24, 49506u);
        float cx = it->position.x + (float)(it->width / 2);
        float cy = it->position.y + (float)(it->height / 2);
        rc = tr_dust_require_culled_near(sim, it->position.x, it->position.y,
                                         it->width, it->height, 64, "Item.cs:49508");
        if (rc != TR_TICK_OK)
            return rc;
        slot = dust_dummy(sim);
        if (!slot)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000] missing Item.cs 49508");
        for (k = 0; k < num; k++) {
            f = ck_obj_field(slot, "velocity");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.x *= 8.0f;
                f->u.vec2.y *= 8.0f;
                f->u.vec2.y -= 1.0f;
            }
            f = ck_obj_field(slot, "position");
            if (f && f->kind == TR_CK_KIND_VEC2) {
                f->u.vec2.x = (f->u.vec2.x + cx) * 0.5f;
                f->u.vec2.y = (f->u.vec2.y + cy) * 0.5f;
            }
            f = ck_obj_field(slot, "noGravity");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
            f = ck_obj_field(slot, "noLight");
            if (f && f->kind == TR_CK_KIND_BOOL)
                f->b = 1u;
        }
        it->active = 0;
        it->type = 0;
        it->stack = 0;
    }
    return TR_TICK_OK;
}

/* Item.UpdateItem_VisualEffects type 75 (Fallen Star). Item.cs 50373-50381.
 * Lighting is presentation. Every 12 ticks NewDustPerfect: three
 * Main.rand.NextFloat draws, then Dust.NewDust (on-screen dust is live in
 * client-faithful full mode; off screen the writes land on dust[6000]). */
static int fallen_star_visual(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    float nf, ang, ex, ey, k, px, py, vy;

    if (it->time_since_item_spawned % 12 != 0)
        return TR_TICK_OK;
    nf = (float)tr_rng_next_double(&sim->main_rand, 50376u);
    ang = 0.0f + 6.28318548f * nf; /* NextVector2Unit, Utils.cs 762 */
    ex = (float)cos((double)ang) * (float)it->width;
    ey = (float)sin((double)ang) * ((float)it->height * 0.6f);
    k = 0.3f + (float)tr_rng_next_double(&sim->main_rand, 50376u) * 0.5f;
    px = it->position.x + (float)(it->width / 2) + 0.0f + ex * k;
    py = it->position.y + (float)(it->height / 2) + (float)it->height * 0.2f + ey * k;
    vy = (0.0f - (float)tr_rng_next_double(&sim->main_rand, 50376u)) * 0.3f - 1.5f;
    /* Dust.NewDustPerfect(pos, 228, vel, 127) Dust.cs 98-105: NewDust
     * (culls to Main.dust[6000] off screen), then position and velocity;
     * the caller sets scale, fadeIn, noGravity, noLight (Item.cs 50377-50380). */
    {
        int32_t dslot = 6000;
        int rc = tr_npc_dust_new(sim, px, py, 0, 0, 228, 0.0f, 0.0f, 127, 0, 0, 0, 0, 1.0f,
                                 &dslot);
        if (rc != TR_TICK_OK) return rc;
        if ((rc = tr_npc_dust_set_vec2(sim, dslot, "position", px, py)) != TR_TICK_OK) return rc;
        if ((rc = tr_npc_dust_set_vec2(sim, dslot, "velocity", 0.0f, vy)) != TR_TICK_OK) return rc;
        if ((rc = tr_npc_dust_set_f32(sim, dslot, "scale", 0.5f)) != TR_TICK_OK) return rc;
        if ((rc = tr_npc_dust_set_f32(sim, dslot, "fadeIn", 1.1f)) != TR_TICK_OK) return rc;
        if ((rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1)) != TR_TICK_OK) return rc;
        return tr_npc_dust_set_bool(sim, dslot, "noLight", 1);
    }
}

/* Pixie Dust dropped-item dust. Item.cs 50125-50127 (critters lane). */
static int pixie_dust_visual(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    int32_t dslot = 6000;
    int rc = tr_npc_dust_new(sim, it->position.x, it->position.y, it->width, it->height, 55,
                             0.0f, 0.0f, 200, it->color.r, it->color.g, it->color.b,
                             it->color.a, 1.0f, &dslot);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, dslot, 0.3f, 0.3f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_mul(sim, dslot, 0.5f);
    return rc;
}

static int monsters_special(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    int flag = 0;
    int32_t j;
    int32_t n;
    int32_t ix, iy, iw, ih;

    /* Item.cs 49871-49899. Copper helmet conversion. */
    if ((it->type == 89 || it->type == 3507)
        && !sim->world.npc_unlocked_slime_copper_spawn)
        flag = 1;
    if (!flag)
        return TR_TICK_OK;
    ix = tr_f32_to_i32(it->position.x);
    iy = tr_f32_to_i32(it->position.y);
    iw = it->width;
    ih = it->height;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (j = 0; j < n; j++) {
        tr_tick_npc_t *npc = &sim->npcs[j];
        if (!npc->active || !flag || npc->type < 0)
            continue;
        if (!tr_npc_sets_can_convert_into_copper_slime_town_npc(npc->type))
            continue;
        if (rect_intersects(ix, iy, iw, ih,
                            tr_f32_to_i32(npc->position.x),
                            tr_f32_to_i32(npc->position.y),
                            npc->width, npc->height)) {
            /* Item.cs 49889-49901: TransformCopperSlime, then the helmet
             * resets (SetDefaults) and goes inactive. */
            int rc = tr_npc_transform_copper_slime(sim, j);
            if (rc != TR_TICK_OK)
                return rc;
            {
                /* Item.SetDefaults() keeps the Entity size (Item.cs 48324). */
                int32_t wd = it->width, ht = it->height;
                rc = tr_item_set_defaults_in_place(it, 0);
                if (rc != TR_TICK_OK)
                    return rc;
                it->width = wd;
                it->height = ht;
            }
            it->active = 0;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int monsters_money(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_item_t *it = &sim->items[i];
    int32_t j;
    int32_t n;
    int32_t ix, iy, iw, ih;

    /* Item.GetPickedUpByMonsters_Money Item.cs 49902-49971. NetMessage
     * 92 and 21 are netMode 1 and 2 only. */
    ix = tr_f32_to_i32(it->position.x);
    iy = tr_f32_to_i32(it->position.y);
    iw = it->width;
    ih = it->height;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    for (j = 0; j < n; j++) {
        tr_tick_npc_t *npc = &sim->npcs[j];
        float num;
        float num2;
        float num3;
        int32_t num4;
        float num5;
        int32_t num6;
        int32_t num7;
        int rc;

        if (!npc->active || npc->life_max <= 5 || npc->friendly
            || npc->immortal || npc->dont_take_damage
            || tr_npc_sets_cant_take_lunch_money(npc->type))
            continue;
        num = (float)it->stack;
        num2 = 1.0f;
        if (it->type == 72)
            num2 = 100.0f;
        if (it->type == 73)
            num2 = 10000.0f;
        if (it->type == 74)
            num2 = 1000000.0f;
        num *= num2;
        num3 = (float)npc->extra_value;
        num4 = npc->real_life;
        if (num4 >= 0 && num4 < n && sim->npcs[num4].active)
            num3 = (float)sim->npcs[num4].extra_value;
        else
            num4 = -1;
        if (!(num3 < num) || !(num3 + num < 999000000.0f))
            continue;
        if (!rect_intersects(ix, iy, iw, ih,
                             tr_f32_to_i32(npc->position.x),
                             tr_f32_to_i32(npc->position.y),
                             npc->width, npc->height))
            continue;
        num5 = (float)tr_rng_next_range(&sim->main_rand, 50, 76, 49934u) * 0.01f;
        if (it->type == 71)
            num5 += (float)tr_rng_next_max(&sim->main_rand, 51, 49936u) * 0.01f;
        if (it->type == 72)
            num5 += (float)tr_rng_next_max(&sim->main_rand, 26, 49939u) * 0.01f;
        if (num5 > 1.0f)
            num5 = 1.0f;
        num6 = (int32_t)((float)it->stack * num5);
        if (num6 < 1)
            num6 = 1;
        if (num6 > it->stack)
            num6 = it->stack;
        it->stack -= num6;
        num7 = (int32_t)((float)num6 * num2);
        npc->extra_value += num7;
        if (sim->world.net_mode == 0) {
            rc = money_ping(sim, npc, it->position.x, it->position.y);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (it->stack <= 0) {
            set_defaults_zero(sim, it);
            it->active = 0;
        }
        (void)num4;
    }
    return TR_TICK_OK;
}

enum { TR_ITEM_EDGE_CAP = 64 };

/* Collision._cacheForConveyorBelts backing storage: per-sim pool id 1
 * (tr_tick_sim_pool; the list value points into it after the call). */
enum { TR_ITEM_POOL_EDGE_PTS = 1 };

static int32_t s_conveyor_hint = -1;

static tr_ck_value_t *conveyor_list(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    /* Remembered index, checked by name before use. */
    i = s_conveyor_hint;
    if (i >= 0 && i < sec->field_count && sec->fields[i].name
        && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0)
        return &sec->fields[i].value;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name
            && strcmp(sec->fields[i].name, "Terraria.Collision._cacheForConveyorBelts") == 0) {
            s_conveyor_hint = i;
            return &sec->fields[i].value;
        }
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
    return tr_ck_obj_field_fast(obj, name);
}

static int ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_I32)
        return -1;
    f->u.i32 = v;
    return 0;
}

static int ck_set_u8(tr_ck_value_t *obj, const char *name, uint8_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || (f->kind != TR_CK_KIND_U8 && f->kind != TR_CK_KIND_I8))
        return -1;
    if (f->kind == TR_CK_KIND_U8)
        f->u8v = v;
    else
        f->i8v = (int8_t)v;
    return 0;
}

static int ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}


static tr_ck_value_t *dust_dummy(tr_tick_sim_t *sim)
{
    tr_ck_value_t *dusts;

    if (!sim->ck)
        return NULL;
    dusts = ck_named(&sim->ck->bin_section[3], "Main.dust");
    if (!dusts || (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        || dusts->n < 6001 || !dusts->u.seq.items)
        return NULL;
    return &dusts->u.seq.items[6000];
}


static int i32_sign(int32_t v)
{
    if (v > 0)
        return 1;
    if (v < 0)
        return -1;
    return 0;
}

static int rect_intersects(int32_t x1, int32_t y1, int32_t w1, int32_t h1,
                           int32_t x2, int32_t y2, int32_t w2, int32_t h2)
{
    return x1 < x2 + w2 && x1 + w1 > x2 && y1 < y2 + h2 && y1 + h1 > y2;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_shimmer_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (w->liquid[id].amount <= 0)
        return 0;
    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 3;
}

static int32_t shimmer_equiv_type(int32_t type)
{
    int32_t eq;

    eq = tr_item_sets_shimmer_counts_as_item(type);
    if (eq != -1)
        return eq;
    return type;
}

static int set_defaults_keep_pose(tr_tick_sim_t *sim, tr_tick_item_t *it,
                                  uint32_t id)
{
    tr_tick_vec2_t pos;
    tr_tick_vec2_t vel;
    int32_t who;
    uint8_t new_and_shiny;
    int32_t no_grab;
    int32_t spawned;
    int rc;

    /* ResetStats does not clear position, velocity, whoAmI, or newAndShiny. */
    pos = it->position;
    vel = it->velocity;
    who = it->who_am_i;
    new_and_shiny = it->new_and_shiny;
    no_grab = it->no_grab_delay;
    spawned = it->time_since_item_spawned;
    rc = tr_item_apply_defaults(it, id);
    if (rc != TR_TICK_OK)
        return rc;
    it->position = pos;
    it->velocity = vel;
    it->who_am_i = who;
    it->new_and_shiny = new_and_shiny;
    it->no_grab_delay = no_grab;
    it->time_since_item_spawned = spawned;
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2)
        it->player_index_the_item_is_reserved_for = 255;
    else
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    return TR_TICK_OK;
}

static int recipe_row(int32_t idx)
{
    /* The recipe dump is one row per Main.recipe index, in order. */
    if (idx < 0 || idx >= tr_recipes_count() || tr_recipes_index(idx) != idx)
        return -1;
    return idx;
}

static int decraft_available(const tr_tick_sim_t *sim, int row)
{
    /* RecipeLoader.DecraftAvailable. RecipeLoader.cs 168-171. The only
     * DecraftConditions in the dump are the world-evil ones (Recipe.cs
     * 16013-16014). */
    int k, n = tr_recipes_decraft_condition_names_count(row);
    if (tr_recipes_not_decraftable(row))
        return 0;
    for (k = 0; k < n; k++) {
        const char *c = tr_recipes_decraft_condition_names_at(row, k);
        if (strcmp(c, "Conditions.WorldCrimson") == 0) {
            if (!sim->world.world_gen_crimson)
                return 0;
        } else if (strcmp(c, "Conditions.WorldCorrupt") == 0) {
            if (sim->world.world_gen_crimson)
                return 0;
        } else {
            return -1;
        }
    }
    return 1;
}

static int decraft_index(tr_tick_sim_t *sim, int32_t eq, int32_t *out)
{
    /* ShimmerTransforms.GetDecraftingRecipeIndex. ShimmerTransforms.cs
     * 14-35 (critters lane). */
    int32_t k, n = tr_item_sets_crafting_recipe_indices_count(eq);
    *out = -1;
    for (k = 0; k < n; k++) {
        int32_t idx = tr_item_sets_crafting_recipe_indices_at(eq, k);
        int row = recipe_row(idx), ok;
        if (row < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "recipe %d not in the recipe table ShimmerTransforms.cs:30",
                                    (int)idx);
        ok = decraft_available(sim, row);
        if (ok < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DecraftCondition %s RecipeLoader.cs:170",
                                    tr_recipes_decraft_condition_names_at(row, 0));
        if (ok) {
            *out = idx;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int recipe_contains(int row, int32_t type)
{
    /* Recipe.ContainsIngredient over requiredItemQuickLookup (Recipe.cs
     * 16063, 14670-14691). A required item in an accepted group becomes the
     * group's fake id there; groups never hold 154 or 1101, so a plain type
     * match is enough. */
    int k, n = tr_recipes_required_item_count(row);
    for (k = 0; k < n; k++) {
        int32_t t = tr_recipes_required_item_type(row, k);
        if (t == 0)
            break;
        if (t == type)
            return 1;
    }
    return 0;
}

static int transform_locked(tr_tick_sim_t *sim, int32_t eq, int32_t *idx_out)
{
    /* ShimmerTransforms.IsItemTransformLocked. ShimmerTransforms.cs 37-53.
     * Returns 1 locked, 0 not, <0 on a sim failure. */
    int32_t idx;
    int rc = decraft_index(sim, eq, &idx), row;
    if (rc != TR_TICK_OK)
        return -rc;
    *idx_out = idx;
    if (idx < 0)
        return 0;
    row = recipe_row(idx);
    if (!sim->world.npc_downed_boss3 && recipe_contains(row, 154))
        return 1;
    if (!sim->world.npc_downed_golem_boss && recipe_contains(row, 1101))
        return 1;
    return decraft_available(sim, row) ? 0 : 1;
}

static int can_shimmer(tr_tick_sim_t *sim, const tr_tick_item_t *it)
{
    /* Item.CanShimmer. Item.cs 48950-48970 (critters lane). */
    int32_t eq = shimmer_equiv_type(it->type), idx = -1;
    int flag = 0, locked;

    locked = transform_locked(sim, eq, &idx);
    if (locked < 0)
        return locked; /* negative: the sim already failed with -locked */
    if (locked)
        return 0;
    if ((it->type == 1326 || it->type == 779 || it->type == 3031 || it->type == 5364)
        && sim->world.npc_downed_moonlord)
        flag = 1;
    if (it->type == 4986 && !sim->world.npc_unlocked_slime_rainbow_spawn)
        flag = 1;
    if (it->type == 3461 || it->create_tile == 139)
        flag = 1;
    /* FindDecraftAmount. Item.cs 48999-49006. */
    if (!flag && tr_item_sets_shimmer_transform_to_item(eq) <= 0
        && !(idx >= 0 && it->stack / tr_recipes_create_item_stack(recipe_row(idx)) > 0)
        && tr_item_sets_coin_luck_value(it->type) <= 0)
        return it->make_npc > 0;
    return 1;
}

int tr_item_shimmer_effect(tr_tick_sim_t *sim, float cx, float cy)
{
    /* Item.ShimmerEffect. Item.cs 49263-49284 (real dust, critters lane).
     * The sound is presentation. */
    static const uint8_t col[4][3] = { { 255, 255, 210 }, { 190, 245, 255 },
                                       { 255, 150, 255 }, { 190, 175, 255 } };
    int i, rc;
    for (i = 0; i < 20; i++) {
        int32_t ds = 6000, k;
        rc = tr_npc_dust_new(sim, cx, cy, 1, 1, 309, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_mul(sim, ds, 1.2f);
        if (rc != TR_TICK_OK)
            return rc;
        k = tr_rng_next_max(&sim->main_rand, 6, 49269u);
        if (k > 3)
            k = 3;
        rc = tr_npc_dust_set_color(sim, ds, "color", col[k][0], col[k][1], col[k][2], 255);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int shimmer_spawn_rest(tr_tick_sim_t *sim, const tr_tick_item_t *it, int32_t stack_size)
{
    /* Item.cs 49120-49136: the overflow stacks. */
    while (stack_size > 0) {
        int32_t slot = -1;
        tr_tick_item_t *n;
        int rc = tr_item_new_item(sim, (int32_t)it->position.x, (int32_t)it->position.y, it->width,
                                  it->height, it->type, 1, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "GetShimmered NewItem Item.cs:49123");
        n = &sim->items[slot];
        n->stack = stack_size;
        if (n->stack > it->max_stack)
            n->stack = it->max_stack;
        stack_size -= n->stack;
        n->shimmer_time = 1.0f;
        n->shimmered = 1;
        n->shimmer_wet = 1;
        n->wet = 1;
        n->velocity.x *= 0.1f;
        n->velocity.y *= 0.1f;
        n->player_index_the_item_is_reserved_for = sim->world.my_player;
    }
    return TR_TICK_OK;
}

static int shimmer_decraft(tr_tick_sim_t *sim, tr_tick_item_t *it, int row)
{
    /* Decrafting. Item.cs 49179-49235 (critters lane). Net messages are
     * presentation; num14 is never incremented, so every spread item's
     * velocity.X is negated. */
    int32_t num13 = it->stack / tr_recipes_create_item_stack(row);
    int custom = tr_recipes_custom_shimmer_results_count(row) > 0;
    int32_t n = custom ? tr_recipes_custom_shimmer_results_count(row)
                       : tr_recipes_required_item_count(row);
    int flag = tr_recipes_required_item_count(row) > 1;
    int32_t num15 = 0, k;
    for (k = 0; k < n; k++) {
        int32_t type = custom ? tr_recipes_custom_shimmer_results_type(row, k)
                              : tr_recipes_required_item_type(row, k);
        int32_t st = custom ? tr_recipes_custom_shimmer_results_stack(row, k)
                            : tr_recipes_required_item_stack(row, k);
        int32_t num16, mx;
        if (type <= 0)
            break;
        num15++;
        num16 = num13 * st;
        if (tr_recipes_alchemy(row)) {
            /* IngredientQuantityRules.Alchemy with isDecrafting. Recipe.TML.cs 32-39. */
            int32_t q;
            for (q = num16; q > 0; q--)
                if (tr_rng_next_max(&sim->main_rand, 3, 36u) == 0)
                    num16--;
        }
        mx = tr_item_defaults_max_stack((uint32_t)type);
        while (num16 > 0) {
            int32_t num18 = num16 > mx ? mx : num16, slot = -1;
            tr_tick_item_t *ni;
            int rc;
            num16 -= num18;
            rc = tr_item_new_item(sim, (int32_t)it->position.x, (int32_t)it->position.y, it->width,
                                  it->height, type, 1, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot < 0 || slot >= TR_TICK_SIM_ITEM_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "decraft NewItem Item.cs:49210");
            ni = &sim->items[slot];
            ni->stack = num18;
            ni->shimmer_time = 1.0f;
            ni->shimmered = 1;
            ni->shimmer_wet = 1;
            ni->wet = 1;
            ni->velocity.x *= 0.1f;
            ni->velocity.y *= 0.1f;
            ni->player_index_the_item_is_reserved_for = sim->world.my_player;
            if (flag) {
                ni->velocity.x = 1.0f * (float)num15;
                ni->velocity.x *= 1.0f + (float)num15 * 0.05f;
                ni->velocity.x *= -1.0f;
            }
        }
    }
    it->stack -= num13 * tr_recipes_create_item_stack(row);
    if (it->stack <= 0) {
        it->stack = 0;
        it->type = 0;
    }
    return TR_TICK_OK;
}

static int get_shimmered(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Item.GetShimmered. Item.cs 49017-49261 (critters lane). Net messages
     * and achievements are presentation. */
    int32_t eq = shimmer_equiv_type(it->type), dest, stack_size, didx = -1;
    int rc;

    rc = decraft_index(sim, eq, &didx);
    if (rc != TR_TICK_OK)
        return rc;
    dest = tr_item_sets_shimmer_transform_to_item(eq);
    if (tr_item_sets_coin_luck_value(eq) > 0) {
        /* Player.AddCoinLuck. Player.cs 15435-15444. */
        tr_tick_player_t *pl = &sim->players[sim->world.my_player];
        float cx = it->position.x + (float)(it->width / 2);
        float cy = it->position.y + (float)(it->height / 2);
        float dx = cx - (pl->position.x + (float)(pl->width / 2));
        float dy = cy - (pl->position.y + (float)(pl->height / 2));
        it->stack *= tr_item_sets_coin_luck_value(eq);
        if (!pl->dead && (float)sqrt((double)(dx * dx + dy * dy)) < 1000.0f) {
            pl->coin_luck += (float)it->stack;
            if (pl->coin_luck > 1000000.0f)
                pl->coin_luck = 1000000.0f;
            pl->luck_needs_sync = 1;
        }
        it->type = 0;
        it->stack = 0;
    } else if ((eq == 1326 || eq == 779 || eq == 3031 || eq == 5364)
               && sim->world.npc_downed_moonlord) {
        int32_t to = eq == 1326 ? 5335 : (eq == 779 ? 5134 : (eq == 3031 ? 5364 : 3031));
        stack_size = it->stack;
        rc = set_defaults_keep_pose(sim, it, (uint32_t)to);
        if (rc != TR_TICK_OK)
            return rc;
        it->stack = stack_size;
        it->shimmered = 1;
    } else if (eq == 3461) {
        static const int32_t by_phase[8] = { 5408, 5401, 5403, 5402, 5406, 5407, 5405, 5404 };
        int32_t ph = sim->world.moon_phase;
        int32_t to = ph >= 0 && ph < 8 ? by_phase[ph] : 5406;
        stack_size = it->stack;
        rc = set_defaults_keep_pose(sim, it, (uint32_t)to);
        if (rc != TR_TICK_OK)
            return rc;
        it->stack = stack_size;
        it->shimmered = 1;
    } else if (it->create_tile == 139) {
        stack_size = it->stack;
        rc = set_defaults_keep_pose(sim, it, 576u);
        if (rc != TR_TICK_OK)
            return rc;
        it->stack = stack_size;
        it->shimmered = 1;
    } else if (dest > 0) {
        stack_size = it->stack;
        rc = set_defaults_keep_pose(sim, it, (uint32_t)dest);
        if (rc != TR_TICK_OK)
            return rc;
        it->stack = stack_size;
        if (it->stack > it->max_stack)
            it->stack = it->max_stack;
        stack_size -= it->stack;
        it->shimmered = 1;
        rc = shimmer_spawn_rest(sim, it, stack_size);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (it->type == 4986) {
        int32_t slot = -1;
        if (sim->world.npc_unlocked_slime_rainbow_spawn)
            return TR_TICK_OK;
        sim->world.npc_unlocked_slime_rainbow_spawn = 1;
        rc = tr_npc_new(sim, (int32_t)(it->position.x + (float)(it->width / 2)) + 4,
                        (int32_t)(it->position.y + (float)(it->height / 2)), 681, 0, 0.0f, 0.0f,
                        0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < 200) {
            sim->npcs[slot].velocity = it->velocity;
            sim->npcs[slot].net_update = 1;
            sim->npcs[slot].shimmer_transparency = 1.0f;
        }
        it->stack--;
        if (it->stack <= 0)
            it->type = 0;
    } else if (it->make_npc > 0) {
        int32_t num10 = 50, num11 = 0, k;
        for (k = 0; k < 200 && k < TR_TICK_SIM_NPC_CAP; k++) {
            if (!sim->npcs[k].active && ++num11 >= it->stack)
                break;
        }
        if (it->stack <= 0)
            num11 = 0;
        else if (num11 > it->stack)
            num11 = it->stack;
        while (num10 > 0 && num11 > 0 && it->stack > 0) {
            int32_t slot = -1, to = tr_npc_sets_shimmer_transform_to_npc(it->make_npc);
            tr_tick_player_t *pl = &sim->players[sim->world.my_player];
            int32_t bx = (int32_t)(it->position.x + (float)(it->width / 2));
            int32_t by = (int32_t)(it->position.y + (float)it->height);
            num10--;
            num11--;
            it->stack--;
            rc = to < 0 ? tr_player_release_npc(sim, pl, bx, by, it->make_npc, it->place_style, &slot)
                        : tr_player_release_npc(sim, pl, bx, by, to, 0, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < 200)
                sim->npcs[slot].shimmer_transparency = 1.0f;
        }
        it->shimmered = 1;
        if (it->stack <= 0)
            it->type = 0;
    } else if (didx >= 0) {
        rc = shimmer_decraft(sim, it, recipe_row(didx));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->stack > 0)
        it->shimmer_time = 1.0f;
    else
        it->shimmer_time = 0.0f;
    it->shimmer_wet = 1;
    it->wet = 1;
    it->velocity.x *= 0.1f;
    it->velocity.y *= 0.1f;
    if (sim->world.net_mode == 0) {
        rc = tr_item_shimmer_effect(sim, it->position.x + (float)(it->width / 2),
                            it->position.y + (float)(it->height / 2));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->stack == 0) {
        it->make_npc = -1;
        it->active = 0;
    }
    return TR_TICK_OK;
}

static int item_shimmering(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    int can;
    int32_t tx;
    int32_t ty;

    can = can_shimmer(sim, it);
    if (can < 0)
        return -can;
    if (can) {
        tx = tr_f32_to_i32((it->position.x + (float)(it->width / 2)) / 16.0f);
        ty = tr_f32_to_i32(it->position.y / 16.0f - 1.0f);
        if (!tile_in_world(&sim->ck->world, tx, ty)
            || !tile_shimmer_liquid(&sim->ck->world, tx, ty))
            return TR_TICK_OK;
        if (it->player_index_the_item_is_reserved_for == sim->world.my_player
            && sim->world.net_mode != 1) {
            it->shimmer_time += 0.01f;
            if (it->shimmer_time > 0.9f) {
                it->shimmer_time = 0.9f;
                return get_shimmered(sim, it);
            }
        } else {
            it->shimmer_time += 0.01f;
            if (it->shimmer_time > 1.0f)
                it->shimmer_time = 1.0f;
        }
        return TR_TICK_OK;
    }
    if (it->shimmer_time > 0.0f) {
        it->shimmer_time -= 0.01f;
        if (it->shimmer_time < 0.0f)
            it->shimmer_time = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_money_ping(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float px, float py)
{
    return money_ping(sim, npc, px, py);
}

static int money_ping(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float px, float py)
{
    /* NPC.moneyPing NPC.cs 73505-73520. Sound skipped; real Dust.NewDust
     * (off-screen the dummy 6000 takes the writes). */
    int32_t num = 244;
    int i, rc;

    if (npc->extra_value >= 1000000)
        num = 247;
    else if (npc->extra_value >= 10000)
        num = 246;
    else if (npc->extra_value >= 100)
        num = 245;
    for (i = 0; i < 20; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, px - 1.0f, py - 2.0f, 10, 14, num, 0.0f, 0.0f, 254, 0, 0, 0,
                             0, 0.25f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int gore_new(tr_tick_sim_t *sim, float x, float y, float vx, float vy,
                    int32_t type)
{
    tr_ck_value_t *arr;
    tr_ck_value_t *obj;
    tr_ck_value_t *frame;
    int32_t i;
    int32_t num;
    int32_t dy;
    int32_t dx;

    /* Gore.NewGore Gore.cs 1092-1163. netMode 0 runs the body.
     * ChildSafety.Disabled is true. Types 16/17 from Fallen Star. */
    if (tr_tick_cosmetic_server(sim)) /* Gore.cs 1094; abort tapes, oracle 0123 */
        return TR_TICK_OK;
    if (type <= 0)
        return TR_TICK_OK;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "gore has no checkpoint");
    arr = ck_named(&sim->ck->bin_section[3], "Main.gore");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.gore missing Item.cs 49483");
    num = 600;
    for (i = 0; i < arr->n && i < 600; i++) {
        tr_ck_value_t *active;
        obj = &arr->u.seq.items[i];
        active = ck_obj_field(obj, "active");
        if (active && active->kind == TR_CK_KIND_BOOL && !active->b) {
            num = i;
            break;
        }
    }
    if (num == 600)
        return TR_TICK_OK;
    obj = &arr->u.seq.items[num];
    frame = ck_obj_field(obj, "Frame");
    if (frame && frame->kind == TR_CK_KIND_OBJECT) {
        ck_set_i32(frame, "PaddingX", 2);
        ck_set_i32(frame, "PaddingY", 2);
        ck_set_u8(frame, "ColumnCount", 1);
        ck_set_u8(frame, "RowCount", 1);
        ck_set_u8(frame, "_currentColumn", 0);
        ck_set_u8(frame, "_currentRow", 0);
    }
    ck_set_u8(obj, "frameCounter", 0);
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
    ck_set_f32(obj, "scale", 1.0f);
    if (sim->world.gore_gore_time == 0 || type == 11 || type == 12
        || type == 13 || type == 16 || type == 17 || type == 61
        || type == 62 || type == 63 || type == 99 || type == 220
        || type == 221 || type == 222 || type == 435 || type == 436
        || type == 437 || (type >= 861 && type <= 862)) {
        ck_set_bool(obj, "sticky", 0);
    } else if (type >= 375 && type <= 377) {
        ck_set_bool(obj, "sticky", 0);
        ck_set_i32(obj, "alpha", 100);
    } else {
        ck_set_bool(obj, "sticky", 1);
        ck_set_i32(obj, "timeLeft", sim->world.gore_gore_time);
    }
    if (type == 16 || type == 17) {
        ck_set_i32(obj, "alpha", 100);
        ck_set_f32(obj, "scale", 0.7f);
        ck_set_f32(obj, "light", 1.0f);
    }
    return TR_TICK_OK;
}

static int vec_between(float x, float y, float minx, float miny,
                       float maxx, float maxy)
{
    if (x >= minx && x <= maxx && y >= miny)
        return y <= maxy;
    return 0;
}

static void closest_on_line(float px, float py, float ax, float ay,
                            float bx, float by, float *ox, float *oy)
{
    float vx = px - ax;
    float vy = py - ay;
    float lx = bx - ax;
    float ly = by - ay;
    float num = lx * lx + ly * ly;
    float num2;

    num2 = (vx * lx + vy * ly) / num;
    if (num2 < 0.0f) {
        *ox = ax;
        *oy = ay;
        return;
    }
    if (num2 > 1.0f) {
        *ox = bx;
        *oy = by;
        return;
    }
    *ox = ax + lx * num2;
    *oy = ay + ly * num2;
}

static int rect_line_collision(float r0x, float r0y, float r1x, float r1y,
                               float x0, float y0, float x1, float y1)
{
    float cx, cy;
    float vx = r0x;
    float vy = r1y;

    if (vec_between(x0, y0, r0x, r0y, r1x, r1y)
        || vec_between(x1, y1, r0x, r0y, r1x, r1y))
        return 1;
    closest_on_line(r0x, r0y, x0, y0, x1, y1, &cx, &cy);
    /* Utils.RectangleLineCollision Utils.cs 1070. The loop always tests
     * array[0] against (rectTopLeft, left-bottom). Port that compare. */
    if (vec_between(cx, cy, r0x, r0y, vx, vy))
        return 1;
    return 0;
}

static int aabb_aabb(float x1, float y1, float w1, float h1,
                     float x2, float y2, float w2, float h2)
{
    if (x1 < x2 + w2 && y1 < y2 + h2 && x1 + w1 > x2)
        return y1 + h1 > y2;
    return 0;
}

static void vec_rotated_by(float x, float y, float radians, float *ox, float *oy)
{
    float c = (float)cos((double)radians);
    float s = (float)sin((double)radians);
    *ox = 0.0f + (x * c - y * s);
    *oy = 0.0f + (x * s + y * c);
}

static int aabb_line_width(float ox, float oy, float ow, float oh,
                           float x0, float y0, float x1, float y1,
                           float line_width)
{
    float num = line_width * 0.5f;
    float px = x0;
    float py = y0;
    float dw = x1 - x0;
    float dh = y1 - y0;
    float vx, vy, sx, sy, s2x, s2y, s3x, s3y;
    float lx, ly, nlen, n3;
    float ax[4], ay[4];
    float collision_point;
    int result;
    int i;

    if (dw > 0.0f) {
        dw += line_width;
        px -= num;
    } else {
        px += dw - num;
        dw = 0.0f - dw + line_width;
    }
    if (dh > 0.0f) {
        dh += line_width;
        py -= num;
    } else {
        py += dh - num;
        dh = 0.0f - dh + line_width;
    }
    if (!aabb_aabb(ox, oy, ow, oh, px, py, dw, dh))
        return 0;
    vx = ox - x0;
    vy = oy - y0;
    sx = vx + ow;
    sy = vy + oh;
    s2x = vx;
    s2y = sy;
    s3x = sx;
    s3y = vy;
    lx = x1 - x0;
    ly = y1 - y0;
    nlen = (float)sqrt((double)(lx * lx + ly * ly));
    n3 = (float)atan2((double)ly, (double)lx);
    vec_rotated_by(vx, vy, 0.0f - n3, &ax[0], &ay[0]);
    vec_rotated_by(s3x, s3y, 0.0f - n3, &ax[1], &ay[1]);
    vec_rotated_by(sx, sy, 0.0f - n3, &ax[2], &ay[2]);
    vec_rotated_by(s2x, s2y, 0.0f - n3, &ax[3], &ay[3]);
    collision_point = nlen;
    result = 0;
    for (i = 0; i < 4; i++) {
        if (fabsf(ay[i]) < num && ax[i] < collision_point && ax[i] >= 0.0f) {
            collision_point = ax[i];
            result = 1;
        }
    }
    {
        float v3x = 0.0f, v3y = num;
        float v4x = nlen, v4y = num;
        float v5x = 0.0f, v5y = 0.0f - num;
        float v6x = nlen, v6y = 0.0f - num;
        int j;
        for (j = 0; j < 4; j++) {
            int num4 = (j + 1) % 4;
            float v7x = v4x - v3x;
            float v7y = v4y - v3y;
            float v8x = ax[num4] - ax[j];
            float v8y = ay[num4] - ay[j];
            float num5 = v7x * v8y - v7y * v8x;
            if (num5 != 0.0f) {
                float v9x = ax[j] - v3x;
                float v9y = ay[j] - v3y;
                float num6 = (v9x * v8y - v9y * v8x) / num5;
                if (num6 >= 0.0f && num6 <= 1.0f) {
                    float num7 = (v9x * v7y - v9y * v7x) / num5;
                    if (num7 >= 0.0f && num7 <= 1.0f) {
                        result = 1;
                        if (v3x + num6 * v7x < collision_point)
                            collision_point = v3x + num6 * v7x;
                    }
                }
            }
            v7x = v6x - v5x;
            v7y = v6y - v5y;
            num5 = v7x * v8y - v7y * v8x;
            if (num5 == 0.0f)
                continue;
            {
                float v10x = ax[j] - v5x;
                float v10y = ay[j] - v5y;
                float num8 = (v10x * v8y - v10y * v8x) / num5;
                if (num8 >= 0.0f && num8 <= 1.0f) {
                    float num9 = (v10x * v7y - v10y * v7x) / num5;
                    if (num9 >= 0.0f && num9 <= 1.0f) {
                        result = 1;
                        if (v5x + num8 * v7x < collision_point)
                            collision_point = v5x + num8 * v7x;
                    }
                }
            }
        }
    }
    (void)collision_point;
    return result;
}

static int aabb_v_line2(float ax, float ay, float aw, float ah,
                        float x0, float y0, float x1, float y1)
{
    if (!rect_line_collision(ax, ay, ax + aw, ay + ah, x0, y0, x1, y1))
        return aabb_line_width(ax, ay, aw, ah, x0, y0, x1, y1, 0.0001f);
    return 1;
}

static int step_conveyor_belt(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Collision.StepConveyorBelt Collision.cs 2823. Hitbox.Inflate is a
     * property copy and does not mutate the item. GetEntityEdgeTiles
     * Collision.cs 2782 with left=false, right=false fills the cache. */
    int32_t num, num2, num3, num4, num5, num6, i, n;
    tr_ck_value_t *list;
    tr_world_t *w;
    tr_ck_value_t *edge_pts;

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
    edge_pts = (tr_ck_value_t *)tr_tick_sim_pool(sim, TR_ITEM_POOL_EDGE_PTS,
                                                   sizeof(tr_ck_value_t) * TR_ITEM_EDGE_CAP);
    if (!edge_pts)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "conveyor edge pool");
    for (i = num; i <= num + num5; i++) {
        if (n + 2 > TR_ITEM_EDGE_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Collision.GetEntityEdgeTiles overflow Collision.cs:2782");
        }
        edge_pts[n].kind = TR_CK_KIND_POINT;
        edge_pts[n].n = 0;
        edge_pts[n].u.point.x = i;
        edge_pts[n].u.point.y = num2;
        n++;
        edge_pts[n].kind = TR_CK_KIND_POINT;
        edge_pts[n].n = 0;
        edge_pts[n].u.point.x = i;
        edge_pts[n].u.point.y = num2 + num6;
        n++;
    }
    list = conveyor_list(sim);
    if (!list || (list->kind != TR_CK_KIND_LIST && list->kind != TR_CK_KIND_ARRAY)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "missing Collision._cacheForConveyorBelts");
    }
    list->n = n;
    list->u.seq.items = edge_pts;
    sim->world.collision_cache_for_conveyor_belts = n;

    w = &sim->ck->world;
    {
        int32_t acc = 0;
        int32_t acc2 = 0;
        int flag = 0;
        float grav_dir = 1.0f;
        float vx = 0.0001f;
        for (i = 0; i < n; i++) {
            int32_t tx = edge_pts[i].u.point.x;
            int32_t ty = edge_pts[i].u.point.y;
            size_t id;
            uint16_t type;
            int32_t dir;
            uint32_t bits;
            int32_t slope;
            int half;
            float lsx, lsy, lex, ley, ls2x, ls2y, le2x, le2y;
            int32_t hit;
            float px, py, sx, sy;
            if (!tile_in_world(w, tx, ty))
                continue;
            id = tr_tile_id(w, tx, ty);
            bits = w->state[id].bits;
            if ((bits & TR_STATE_ACTIVE) == 0)
                continue;
            if ((bits & TR_STATE_ACTUATED) != 0)
                continue;
            type = w->tile_type[id];
            dir = tr_tile_sets_conveyor_direction((int32_t)type);
            if (dir == 0)
                continue;
            lsx = ls2x = (float)(tx * 16);
            lex = le2x = (float)(tx * 16 + 16);
            slope = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
            half = (bits & TR_STATE_HALF_BLOCK) != 0;
            switch (slope) {
            case 1:
                ls2y = (float)(ty * 16);
                le2y = ley = lsy = (float)(ty * 16 + 16);
                break;
            case 2:
                le2y = (float)(ty * 16);
                ls2y = ley = lsy = (float)(ty * 16 + 16);
                break;
            case 3:
                ley = ls2y = le2y = (float)(ty * 16);
                lsy = (float)(ty * 16 + 16);
                break;
            case 4:
                lsy = ls2y = le2y = (float)(ty * 16);
                ley = (float)(ty * 16 + 16);
                break;
            default:
                if (half)
                    ls2y = le2y = (float)(ty * 16 + 8);
                else
                    ls2y = le2y = (float)(ty * 16);
                lsy = ley = (float)(ty * 16 + 16);
                break;
            }
            hit = 0;
            px = it->position.x - vx;
            py = it->position.y - vx;
            sx = (float)it->width + vx * 2.0f;
            sy = (float)it->height + vx * 2.0f;
            if (!tr_tile_sets_platforms((int32_t)type)
                && aabb_v_line2(px, py, sx, sy, lsx, lsy, lex, ley))
                hit--;
            if (aabb_v_line2(px, py, sx, sy, ls2x, ls2y, le2x, le2y))
                hit++;
            if (hit != 0) {
                flag = 1;
                acc += dir * hit * (int32_t)grav_dir;
                if (slope == 2 || slope == 4)
                    acc2 += (int32_t)grav_dir * -dir;
                if (slope == 1 || slope == 3)
                    acc2 -= (int32_t)grav_dir * -dir;
            }
        }
        if (flag && acc != 0) {
            tr_collision_ctx_t ctx;
            tr_vec2_t pos;
            tr_vec2_t vel;
            tr_vec2_t clipped;
            float nx, ny, nlen, scale;
            acc = i32_sign(acc);
            acc2 = i32_sign(acc2);
            nx = (float)acc * grav_dir;
            ny = (float)acc2;
            nlen = (float)sqrt((double)(nx * nx + ny * ny));
            scale = 1.0f / nlen;
            vel.x = nx * scale * 2.5f;
            vel.y = ny * scale * 2.5f;
            init_collision_ctx(sim, &ctx);
            pos.x = it->position.x;
            pos.y = it->position.y;
            clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width,
                                                  it->height, 0, 0, 1);
            it->position.x += clipped.x;
            it->position.y += clipped.y;
            sim->world.collision_up = ctx.up ? 1u : 0u;
            sim->world.collision_down = ctx.down ? 1u : 0u;
            init_collision_ctx(sim, &ctx);
            pos.x = it->position.x;
            pos.y = it->position.y;
            vel.x = 0.0f;
            vel.y = 2.5f * grav_dir;
            clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width,
                                                  it->height, 0, 0, 1);
            it->position.x += clipped.x;
            it->position.y += clipped.y;
            sim->world.collision_up = ctx.up ? 1u : 0u;
            sim->world.collision_down = ctx.down ? 1u : 0u;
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
    tr_vec4_t slope;
    int rc;

    REQ(sim->ck && sim->ck->world_owned && sim->ck->world.tile_type,
        "tick world tiles missing");
    if (!it->shimmered && tr_item_sets_item_no_gravity(it->type)) {
        /* Item.cs 49620-49627 */
        it->velocity.x *= 0.95f;
        if ((double)it->velocity.x < 0.1 && (double)it->velocity.x > -0.1)
            it->velocity.x = 0.0f;
        it->velocity.y *= 0.95f;
        if ((double)it->velocity.y < 0.1 && (double)it->velocity.y > -0.1)
            it->velocity.y = 0.0f;
    } else {
        int flag = 0;
        int32_t j;
        int32_t n_items;
        int32_t num;
        if (it->shimmered && it->active) {
            num = 50;
            n_items = sim->item_count;
            if (n_items > TR_ITEM_MAX)
                n_items = TR_ITEM_MAX;
            for (j = 0; j < n_items; j++) {
                tr_tick_item_t *other;
                float num2;
                float num3;
                float cx, cy, ocx, ocy;
                if (i == j)
                    continue;
                other = &sim->items[j];
                if (!other->active || !other->shimmered)
                    continue;
                if (num-- <= 0)
                    break;
                num2 = (float)((it->width + other->width) / 2);
                cx = it->position.x + (float)(it->width / 2);
                cy = it->position.y + (float)(it->height / 2);
                ocx = other->position.x + (float)(other->width / 2);
                ocy = other->position.y + (float)(other->height / 2);
                if (!(fabsf(cx - ocx) <= num2) || !(fabsf(cy - ocy) <= num2))
                    continue;
                flag = 1;
                num3 = (float)sqrt((double)((cx - ocx) * (cx - ocx)
                                            + (cy - ocy) * (cy - ocy)));
                num2 /= num3;
                if (num2 > 10.0f)
                    num2 = 10.0f;
                if (cx < ocx) {
                    if (it->velocity.x > -3.0f * num2)
                        it->velocity.x -= 0.1f * num2;
                    if (other->velocity.x < 3.0f)
                        other->velocity.x += 0.1f * num2;
                } else if (cx > ocx) {
                    if (it->velocity.x < 3.0f * num2)
                        it->velocity.x += 0.1f * num2;
                    if (other->velocity.x > -3.0f)
                        other->velocity.x -= 0.1f * num2;
                } else if (i < j) {
                    if (it->velocity.x > -3.0f * num2)
                        it->velocity.x -= 0.1f * num2;
                    if (other->velocity.x < 3.0f * num2)
                        other->velocity.x += 0.1f * num2;
                }
            }
        }
        /* Item.cs 49674-49683 */
        it->velocity.y += gravity;
        if (it->velocity.y > max_fall)
            it->velocity.y = max_fall;
        it->velocity.x *= 0.95f;
        if ((double)it->velocity.x < 0.1 && (double)it->velocity.x > -0.1)
            it->velocity.x = 0.0f;
        if (flag)
            it->velocity.x *= 0.8f;
    }

    rc = tr_item_liquids_detect(sim, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_item_liquids_clip(sim, it, wet_velocity);
    if (rc != TR_TICK_OK)
        return rc;
    init_collision_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    slope = tr_collision_slope_collision(&ctx, pos, vel, it->width, it->height,
                                         gravity, 0);
    /* Collision.SlopeCollision statics (Collision.cs:1324-1491); its inner
     * TileCollision rewrites up/down. */
    sim->world.collision_up = ctx.up ? 1u : 0u;
    sim->world.collision_down = ctx.down ? 1u : 0u;
    sim->world.collision_stair = ctx.stair ? 1u : 0u;
    sim->world.collision_stair_fall = ctx.stair_fall ? 1u : 0u;
    sim->world.collision_sloping = ctx.sloping ? 1u : 0u;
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
            int32_t pick;
            /* Item.cs 49367-49415. Lighting.AddLight skipped under TerraRL. */
            pick = tr_rng_next_max(&sim->main_rand, 30, 49368u);
            if (pick == 0) {
                /* Real dust (critters lane). */
                static const uint8_t col[4][3] = { { 255, 255, 210 }, { 190, 245, 255 },
                                                   { 255, 150, 255 }, { 190, 175, 255 } };
                int32_t ds = 6000, dx, dy, c;
                float px, py;
                int src = tr_npc_dust_new(sim, it->position.x, it->position.y, it->width,
                                          it->height, 309, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
                if (src != TR_TICK_OK)
                    return src;
                dx = tr_rng_next_range(&sim->main_rand, -8, 5, 49370u);
                dy = tr_rng_next_range(&sim->main_rand, -8, 5, 49371u);
                src = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (src == TR_TICK_OK)
                    src = tr_npc_dust_set_vec2(sim, ds, "position", px + (float)dx, py + (float)dy);
                if (src == TR_TICK_OK)
                    src = tr_npc_dust_scale_mul(sim, ds, 1.1f);
                if (src == TR_TICK_OK)
                    src = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (src != TR_TICK_OK)
                    return src;
                c = tr_rng_next_max(&sim->main_rand, 6, 49374u);
                if (c > 3)
                    c = 3;
                src = tr_npc_dust_set_color(sim, ds, "color", col[c][0], col[c][1], col[c][2], 255);
                if (src != TR_TICK_OK)
                    return src;
            }
            gravity = 0.0f;
            if (it->shimmer_wet) {
                if (it->velocity.y > -4.0f)
                    it->velocity.y -= 0.05f;
            } else {
                int32_t num4 = 2;
                int32_t num5 = tr_f32_to_i32((it->position.x
                                              + (float)(it->width / 2)) / 16.0f);
                int32_t num6 = tr_f32_to_i32((it->position.y
                                              + (float)(it->height / 2)) / 16.0f);
                int flag = 0;
                int32_t j;
                for (j = num6; j < num6 + num4; j++) {
                    if (tile_shimmer_liquid(&sim->ck->world, num5, j)) {
                        flag = 1;
                        break;
                    }
                }
                if (flag) {
                    if (it->velocity.y > -4.0f)
                        it->velocity.y -= 0.05f;
                } else {
                    it->velocity.y *= 0.9f;
                }
            }
        }
        if (it->shimmer_wet && !it->shimmered) {
            rc = item_shimmering(sim, it);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (it->shimmer_time > 0.0f) {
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
            rc = tr_item_check_lava_death(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = despawn_if(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        it->being_grabbed = 0;
    }

    /* Item.UpdateItem_VisualEffects Item.cs:50049-50390: the per-frame
     * lights of glowing drops (light.c) and the draws they make. */
    rc = item_visual_effects(sim, it);
    if (rc != TR_TICK_OK)
        return rc;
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
