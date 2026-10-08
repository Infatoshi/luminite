/* arena_combat.h: the player's item check (Copper Shortsword use spawns
 * projectile 938), projectile slots (AI 161, Projectile.Damage,
 * NPC.StrikeNPC, death and loot), item slots (dropped gel) and
 * GrabItems, on the arena scenario's paths. Owner: combat lane.
 *
 * Ported from the oracle-verified hellstone C (oracle lines in comments):
 *   src/player/item_check.c, item_shoot.c, item_consume.c, item_place.c
 *   src/projectile/projectile_new.c, projectile_update.c, ai_style_161.c
 *   src/npc/combat.c, loot.c, death_events.c, src/item/item_new.c,
 *   item_update.c, item_liquids.c, item_pickup.c.
 * Paths the arena does not take fail closed with TG_UNPORTED(sim, line).
 * Writes that only land in fields the slim sim does not keep are omitted
 * and named where they happen: Main.dust / gore dummy slots (presentation),
 * Main.projectileIdentity (read only by minion UUID lookups),
 * Projectile.miscText (string pool), Player.lastVisualizedSelectedItem
 * (read only by the client draw path; dedServ returns before
 * ApplyUseStyle reads it), Recipe.FindRecipes (UI recipe list).
 * Transcendental math: atan2 (double) in ItemCheck_Shoot useStyle 13 and
 * AI_161 rotation; everything else is + - * / sqrt fmod.
 */
#ifndef TG_ARENA_COMBAT_H
#define TG_ARENA_COMBAT_H

#include "arena_dev.h"
#include "arena_combat_cq.h"

enum {
    TG_ITEM_GEL = 23,
    TG_ITEM_COPPER_SHORTSWORD = 3507,
    TG_PROJ_COPPER_STAB = 938,
    TG_INVENTORY = 59
};

/* ------------------------------------------------------------------ */
/* Shared helpers                                                       */
/* ------------------------------------------------------------------ */

/* System.Math.Round MidpointRounding.ToEven (item_check.c 43). */
TG_HD static int32_t tg_c_math_round(double x)
{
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

TG_HD static inline int tg_c_rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                                             int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

/* Dust.NewDust screen cull, Dust.cs 161-165 (combat.c 167). */
TG_HD static int tg_c_dust_on_screen(const tg_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    return tg_c_rect_intersects(tr_f32_to_i32(px), tr_f32_to_i32(py), 10, 10, rx, ry, rw, rh);
}

/* Main.expertMode (loot.c 152 / item_update.c 73). */
TG_HD static inline int tg_c_expert_mode(const tg_sim_t *sim)
{
    return sim->world.get_good_world || sim->world.override_for_expert_mode;
}

/* Item.IsACoin, item_pickup.c 25. */
TG_HD static inline int tg_c_is_coin(int32_t type)
{
    return ((uint32_t)type - 71u) <= 3u;
}

/* ------------------------------------------------------------------ */
/* Item defaults                                                        */
/* ------------------------------------------------------------------ */

/* tr_item_construct_new, item_new.c 34: `new Item()` field initializers
 * (slim fields only). */
TG_HD static void tg_item_construct_new(tg_item_t *it)
{
    memset(it, 0, sizeof(*it));
    it->direction = 1;
    it->scale = 1.0f;
    it->fishing_pole = 1;
    it->tile_wand = -1;
    it->hair_dye = -1;
    it->own_ignore = -1;
    it->create_tile = -1;
    it->create_wall = -1;
    it->player_index_the_item_is_reserved_for = 255;
    it->mount_type = -1;
}

/* set_defaults_zero, item_update.c 84: Item.SetDefaults(0) (slim fields). */
TG_HD static void tg_item_set_defaults_zero(const tg_sim_t *sim, tg_item_t *it)
{
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2)
        it->player_index_the_item_is_reserved_for = 255;
    else
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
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
    it->reuse_delay = 0;
    it->buff_time = 0;
    it->buff_type = 0;
    it->mount_type = -1;
    it->material = 0;
    it->mana = 0;
    it->wet = 0;
    it->wet_count = 0;
    it->lava_wet = 0;
    it->channel = 0;
    it->time_since_the_item_has_been_reserved_for_someone = 0;
    it->no_melee = 0;
    it->shoot_speed = 0.0f;
    it->active = 0;
    it->alpha = 0;
    it->ammo = 0;
    it->use_ammo = 0;
    it->auto_reuse = 0;
    it->axe = 0;
    it->heal_mana = 0;
    it->potion = 0;
    it->color.r = 0;
    it->color.g = 0;
    it->color.b = 0;
    it->color.a = 0;
    it->consumable = 0;
    it->create_tile = -1;
    it->create_wall = -1;
    it->damage = -1;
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
    it->unique_stack = 0;
    it->favorited = 0;
    it->shoots_every_use = 0;
    it->type = 0;
    it->armor_penetration = 0;
    it->shop_custom_price = 0;
}

/* Item.SetDefaults rows (tg_item_def_t, arena_state.h) for the types the
 * arena can drop: Gel, the slime banners, coins, hearts and stars, and the
 * items a slime can carry (AI_001_Slimes_GenerateItemInsideBody). Built
 * on the host with the verified tr_item_apply_defaults and the item sets
 * (parity.c tg_build_item_defs), shipped in the init blob. */
TG_HD static inline const tg_item_def_t *tg_item_def(const tg_sim_t *sim, int32_t type)
{
    int16_t k;
    if (type <= 0 || type >= TG_ITEM_TYPES || !sim->ck->item_def_index)
        return NULL;
    k = sim->ck->item_def_index[type];
    return k < 0 ? NULL : &sim->ck->item_defs[k];
}

/* Item types the item slots, NewItem and GrabItems port: the def rows. */
TG_HD static inline int tg_c_world_item_ported(const tg_sim_t *sim, int32_t type)
{
    return tg_item_def(sim, type) != NULL;
}

/* tr_item_apply_defaults, item_new.c 76: Item.SetDefaults from the dump
 * rows. Returns 0 when the type has no row (not ported). */
TG_HD static int tg_item_apply_defaults(const tg_sim_t *sim, tg_item_t *it, int32_t type)
{
    const tg_item_def_t *d = tg_item_def(sim, type);
    if (!d)
        return 0;
    *it = d->it;
    return 1;
}

/* Item.UpdateItem_VisualEffects Next(90, 111) light flicker types
 * (item_update.c visual_light_site); 0 for the others. */
TG_HD static inline uint32_t tg_c_visual_light_site(int32_t type)
{
    switch (type) {
    case 5043: return 50052u;
    case 3191: return 50057u;
    case 520: case 3454: return 50062u;
    case 521: case 3455: return 50067u;
    case 547: case 3453: return 50072u;
    case 548: return 50077u;
    case 575: return 50082u;
    case 549: return 50087u;
    case 58: case 1734: case 1867: return 50092u;
    case 184: case 1735: case 1868: case 4143: return 50097u;
    case 522: return 50102u;
    case 1332: return 50107u;
    default: return 0u;
    }
}

/* Item.CanCombineStackInWorld, item_pickup.c 31. */
TG_HD static int tg_item_can_combine_stack_in_world(const tg_item_t *it)
{
    int32_t t = it->type;
    if (t == 75)
        return 0;
    if (it->create_tile < 0 && it->create_wall <= 0
        && (it->ammo <= 0 || it->not_ammo)
        && !it->consumable
        && (t < 205 || t > 207)
        && t != 1128 && t != 530
        && it->dye <= 0
        && !(it->paint > 0 || it->paint_coating > 0))
        return it->material ? 1 : 0;
    return 1;
}

/* Item.NewItem_Inner, item_new.c 263 / Item.cs 50476-50572, for the
 * def-table types. Item.Prefix (prefix.c 703) returns before any draw for
 * pfix 0, for items that cannot take prefixes, and for pfix -1 with
 * maxStack > 1; the def row records whether a -1 roll could draw, and
 * that case fails closed. */
TG_HD static int tg_item_new_item(tg_sim_t *sim, int32_t x, int32_t y, int32_t width,
                                  int32_t height, int32_t type, int32_t stack, int32_t pfix,
                                  int32_t *out_slot)
{
    const tg_item_def_t *def;
    tg_item_t *it;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t slot = -1;
    int32_t i;

    if (sim->world.world_gen_gen)
        return TG_UNPORTED(sim, 50470);
    if (sim->world.item_new_item_disabled)
        return TG_UNPORTED(sim, 50472);
    def = tg_item_def(sim, type);
    if (!def)
        return TG_UNPORTED(sim, 50470);
    if ((type == 58 || type == 184)
        && (sim->world.tenth_anniversary_world || sim->world.halloween || sim->world.x_mas))
        return TG_UNPORTED(sim, 50486);
    if (sim->world.item_cached_item_spawns_by_type[type] != -1)
        return TG_UNPORTED(sim, 50500);
    if (pfix != 0 && def->prefix_draws)
        return TG_UNPORTED(sim, 50542);
    /* Item.cs 50525: Main.item[400] = new Item() is the dummy slot. */
    /* PickAnItemSlotToSpawnItemOn Item.cs 50575 (item_new.c 236). */
    for (i = 0; i < TG_ITEM_CAP; i++) {
        if (!sim->items[i].active && sim->world.time_item_slot_cannot_be_reused_for[i] == 0) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return tg_fail(sim, TG_ERR_CAP, 50575);
    sim->world.time_item_slot_cannot_be_reused_for[slot] = 0;
    it = &sim->items[slot];
    *it = def->it;
    it->stack = stack;
    it->position.x = (float)(x + width / 2 - it->width / 2);
    it->position.y = (float)(y + height / 2 - it->height / 2);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = it->position.x;
    pos.y = it->position.y;
    it->wet = tr_collision_wet_collision(&ctx, pos, it->width, it->height) ? 1 : 0;
    it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 50549u) * 0.1f;
    it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -15, 50550u) * 0.1f;
    if (type == 859 || type == 4743 || type == 520 || type == 521 || def->nebula)
        return TG_UNPORTED(sim, 50553);
    it->active = 1;
    it->time_since_item_spawned = def->spawn_offset;
    sim->world.item_number_of_new_items++;
    if (def->new_and_shiny)
        it->new_and_shiny = 1;
    if (sim->world.net_mode == 0)
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    if (slot + 1 > sim->item_count)
        sim->item_count = slot + 1;
    if (out_slot)
        *out_slot = slot;
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* Projectile spawn / kill                                              */
/* ------------------------------------------------------------------ */

/* Player.TryCancelChannel, projectile_update.c 849. */
TG_HD static void tg_try_cancel_channel(tg_sim_t *sim, tg_projectile_t *proj)
{
    tg_player_t *pl;
    if (proj->owner != 0)
        return;
    pl = &sim->players[0];
    if (pl->channel_shot_cache.projectile_type_expected == proj->type
        && pl->channel_shot_cache.projectile_index_expected == proj->who_am_i)
        pl->channel = 0;
}

/* Projectile.Kill, projectile_update.c 2678 / Projectile.cs 50708, for the
 * shortsword stab (no Kill visual body, no owner drop). */
TG_HD static int tg_projectile_kill(tg_sim_t *sim, tg_projectile_t *proj)
{
    if (!proj->active)
        return TG_OK;
    if (proj->type != TG_PROJ_COPPER_STAB)
        return TG_UNPORTED(sim, 50708);
    /* Main.projectileIdentity[owner][identity] = -1: not kept. */
    proj->time_left = 0;
    /* DontCancelChannelOnKill[938] is false. */
    if (proj->owner == sim->world.my_player)
        tg_try_cancel_channel(sim, proj);
    /* getGoodWorld arms only fire for explosives / 472 / 99. */
    proj->active = 0;
    return TG_OK;
}

/* apply_set_defaults(938), projectile_new.c 210, slim fields only. */
TG_HD static void tg_projectile_defaults_938(tg_projectile_t *proj)
{
    memset(proj, 0, sizeof(*proj));
    proj->active = 1;
    proj->direction = 1;
    proj->height = 18;
    proj->width = 18;
    proj->ai_style = 161;
    proj->extra_updates = 1;
    proj->friendly = 1;
    proj->id_static_npc_hit_cooldown = -1;
    proj->local_npc_hit_cooldown = -2;
    proj->max_penetrate = -1;
    proj->owner = 255;
    proj->owner_hit_check = 1;
    proj->owner_hit_check_distance = 1000.0f;
    proj->penetrate = -1;
    proj->proj_u_uid = -1;
    proj->scale = 1.0f;
    proj->sprite_direction = 1;
    proj->step_speed = 1.0f;
    proj->time_left = 360;
    proj->type = 938;
}

/* tr_projectile_new, projectile_new.c 448 (Projectile.NewProjectile
 * Projectile.cs 9159-9378) for type 938. */
TG_HD static int tg_projectile_new(tg_sim_t *sim, float x, float y, float vx, float vy,
                                   int32_t type, int32_t damage, float knock_back,
                                   int32_t owner, float ai0, float ai1, float ai2,
                                   int32_t *out_slot)
{
    int32_t i;
    int32_t num;
    tg_projectile_t *proj;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;

    if (owner == -1)
        owner = sim->world.my_player;
    if (type != TG_PROJ_COPPER_STAB)
        return TG_UNPORTED(sim, 9159);
    /* Projectile.cs 9164-9173: first inactive slot. A slot past the slim
     * cap is a capacity failure. */
    num = -1;
    for (i = 0; i < TG_PROJECTILE_CAP; i++) {
        if (!sim->projectiles[i].active) {
            num = i;
            break;
        }
    }
    if (num < 0)
        return tg_fail(sim, TG_ERR_CAP, 9164);
    if (num >= sim->projectile_count)
        sim->projectile_count = num + 1;
    proj = &sim->projectiles[num];
    {
        int32_t saved_dir = proj->direction;
        int32_t saved_old_dir = proj->old_direction;
        tr_tick_vec2_t saved_old_pos = proj->old_position;
        tr_tick_vec2_t saved_old_vel = proj->old_velocity;
        tg_projectile_defaults_938(proj);
        /* apply_trail_cache_length: TrailCacheLength[938] is 10. */
        proj->direction = saved_dir;
        if (proj->direction == 0)
            proj->direction = 1;
        proj->old_direction = saved_old_dir;
        proj->old_position = saved_old_pos;
        proj->old_velocity = saved_old_vel;
    }
    proj->position.x = x - (float)proj->width * 0.5f;
    proj->position.y = y - (float)proj->height * 0.5f;
    proj->owner = owner;
    proj->velocity.x = vx;
    proj->velocity.y = vy;
    proj->damage = damage;
    proj->knock_back = knock_back;
    proj->original_damage = damage;
    proj->identity = num;
    proj->who_am_i = num;
    proj->gfx_off_y = 0.0f;
    proj->step_speed = 1.0f;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    wet = tr_collision_wet_collision(&ctx, pos, proj->width, proj->height);
    if (wet < 0)
        return TG_UNPORTED(sim, 9187);
    proj->wet = wet ? 1u : 0u;
    if (proj->ignore_water)
        proj->wet = 0;
    proj->honey_wet = ctx.honey ? 1u : 0u;
    proj->shimmer_wet = ctx.shimmer ? 1u : 0u;
    if (owner < 0 || owner >= 256)
        return TG_UNPORTED(sim, 9193);
    /* Main.projectileIdentity[owner][num] = num: not kept. */
    if (owner == sim->world.my_player) {
        proj->ai[0] = ai0;
        proj->ai[1] = ai1;
        proj->ai[2] = ai2;
    }
    /* NeedsUUID / StardustDragon / golf / timeLeft / 249 arms: not 938. */
    if (owner == sim->world.my_player && owner == 0) {
        tg_player_t *pl = &sim->players[0];
        if (pl->channel_shot_cache.projectile_type_expected == type)
            pl->channel_shot_cache.projectile_index_expected = num;
    }
    *out_slot = num;
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* NPC strike, hit effect, death and loot                               */
/* ------------------------------------------------------------------ */

/* Main.DamageVar with luck, combat.c 279 / Main.cs 57325. */
TG_HD static int32_t tg_c_damage_var(tg_sim_t *sim, float dmg, int32_t percent, float luck)
{
    int32_t roll;
    float num;
    float num2;
    float num3;

    roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f) {
        if ((float)tr_rng_next_double(&sim->main_rand, 57329u) < luck) {
            roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57330u);
            num2 = dmg * (1.0f + (float)roll * 0.01f);
            if (num2 > num)
                num = num2;
        }
    } else if (luck < 0.0f && (float)tr_rng_next_double(&sim->main_rand, 57335u) < -luck) {
        roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57336u);
        num3 = dmg * (1.0f + (float)roll * 0.01f);
        if (num3 < num)
            num = num3;
    }
    return tg_c_math_round((double)num);
}

/* Player.RollLuck, loot.c 285 / Player.cs 15501. */
TG_HD static int32_t tg_c_roll_luck(tg_sim_t *sim, const tg_player_t *pl, int32_t range,
                                    uint32_t site)
{
    int32_t inner;

    if (pl->luck > 0.0f && (float)tr_rng_next_double(&sim->main_rand, 15503u) < pl->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range / 2, range, 15504u);
        return tr_rng_next_max(&sim->main_rand, inner, 15504u);
    }
    if (pl->luck < 0.0f && (float)tr_rng_next_double(&sim->main_rand, 15506u) < -pl->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range, range * 2, 15507u);
        return tr_rng_next_max(&sim->main_rand, inner, 15507u);
    }
    return tr_rng_next_max(&sim->main_rand, range, site);
}

/* Item.NPCtoBanner / BannerToItem (loot.c 76 / 108) and
 * ItemID.Sets.KillsToBanner are lifted (arena_dev_gen.inc). */
TG_HD static inline int32_t tg_c_npc_to_banner(int32_t npc_id)
{
    return tr_item_npc_to_banner(npc_id);
}

TG_HD static inline int32_t tg_c_banner_to_item(int32_t banner)
{
    return tr_item_banner_to_item(banner);
}

TG_HD static inline int32_t tg_c_kills_to_banner(int32_t item)
{
    return tr_item_sets_kills_to_banner(item);
}

/* The NPC types the slim's combat path covers: the green slime (1, with
 * its net ids), the vulture (61), the antlion (69), the flying fish (224)
 * and the umbrella slime (225). Each has no type arm in StrikeNPC, ApplyInteraction or
 * checkDead, is neither a critter nor a jellyfish, and counts toward its
 * banner. */
TG_HD static inline int tg_c_combat_npc(int32_t type)
{
    return type == 1 || type == 61 || type == 69 || type == 224 || type == 225;
}

/* Gore.NewGore Gore.cs 1092-1260 (combat.c gore_new_slot) for the arena's
 * gore types. The CPU port keeps Main.gore in the checkpoint tree and never
 * updates it (tick_in_world.c tr_tick_phase_gore), so a gore stays active
 * once spawned: the slot is the next free one, the two velocity draws
 * happen while one is free, and a gore spawned outside the world is
 * deactivated at once. The slim keeps the live count (parity.c checks it
 * against Main.gore). */
TG_HD static int tg_gore_new(tg_sim_t *sim, float x, float y, int32_t type)
{
    int32_t tx;
    int32_t ty;
    if (sim->world.net_mode == 2 || sim->world.game_paused || sim->world.world_gen_gen)
        return TG_OK;
    if (type <= 0)
        return TG_OK;
    /* Vulture 86-88, flying fish 312-313, umbrella slime 314: none has a
     * NewGore type arm (Gore.cs 1153) or SpecialAI 3. */
    if (!(type >= 86 && type <= 88) && !(type >= 97 && type <= 98) && !(type >= 312 && type <= 314))
        return TG_UNPORTED(sim, 1153);
    if (sim->gore_count >= 600)
        return TG_OK;
    (void)tr_rng_next_range(&sim->main_rand, 10, 31, 1127u);
    (void)tr_rng_next_range(&sim->main_rand, -20, 21, 1128u);
    /* DeactivateIfOutsideOfWorld Gore.cs 245-258. */
    tx = tr_f32_to_i32(x) >> 4;
    ty = tr_f32_to_i32(y) >> 4;
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x || ty >= sim->world.max_tiles_y)
        return TG_OK;
    sim->gore_count++;
    return TG_OK;
}

/* VanillaHitEffect (combat.c hit_effect) for the combat types, with the
 * dust on the slim pool (arena_dust.h), culled off screen before any draw:
 * the green slime's splatter (type 1, NPC.cs 68741), the umbrella slime's
 * (hfx row 225, NPC.cs 68977) and the vulture's blood and gores (hfx row
 * 61, NPC.cs 70277). Color, alpha and the gore scale are presentation. */
TG_HD static int tg_c_hit_effect(tg_sim_t *sim, tg_npc_t *npc, int32_t hit_direction, double dmg)
{
    int32_t i;
    int32_t dust;
    int32_t alpha;
    int rc;

    if (!npc->active)
        return TG_OK;
    if (npc->daybreak && npc->life <= 0)
        return TG_UNPORTED(sim, 66142);
    /* NewDust alpha: the slime's own (type 1), hfx HFX_DUST_BLUE 100 (225),
     * 0 (61). */
    alpha = npc->type == 1 ? npc->alpha : (npc->type == 225 ? 100 : 0);
    if (npc->type == 224) {
        /* combat.c 2416-2447: living blood (dust 5, 20 per lifeMax), on
         * death 10 more and critter_death_gores 312/313 at the position. */
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 20.0; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                                 (float)hit_direction, -1.0f, 0, 1.0f, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            return TG_OK;
        }
        for (i = 0; i < 10; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                             (float)(2 * hit_direction), -2.0f, 0, 1.0f, NULL);
            if (rc != TG_OK)
                return rc;
        }
        rc = tg_gore_new(sim, npc->position.x, npc->position.y, 312);
        if (rc == TG_OK)
            rc = tg_gore_new(sim, npc->position.x, npc->position.y, 313);
        return rc;
    }
    if (npc->type == 1 || npc->type == 225)
        dust = 4;
    else if (npc->type == 61)
        dust = 5;
    else if (npc->type == 69)
        dust = 250; /* hfx row 69, NPC.cs 70222 */
    else
        return TG_UNPORTED(sim, 66064);
    if (npc->life > 0) {
        for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, dust,
                             (float)hit_direction, -1.0f, alpha, 1.0f, NULL);
            if (rc != TG_OK)
                return rc;
        }
        return TG_OK;
    }
    for (i = 0; i < 50; i++) {
        rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, dust,
                         (float)(2 * hit_direction), -2.0f, alpha, 1.0f, NULL);
        if (rc != TG_OK)
            return rc;
    }
    if (npc->type == 225)
        return tg_gore_new(sim, npc->position.x, npc->position.y, 314);
    if (npc->type == 69) {
        rc = tg_gore_new(sim, npc->position.x, npc->position.y, 97);
        if (rc == TG_OK)
            rc = tg_gore_new(sim, npc->position.x, npc->position.y, 98);
        return rc;
    }
    if (npc->type == 61) {
        rc = tg_gore_new(sim, npc->position.x, npc->position.y, 86);
        if (rc == TG_OK)
            rc = tg_gore_new(sim, npc->position.x + 14.0f, npc->position.y, 87);
        if (rc == TG_OK)
            rc = tg_gore_new(sim, npc->position.x + 14.0f, npc->position.y, 88);
        return rc;
    }
    return TG_OK;
}

/* NPCLoot_DropMoney, loot.c drop_money / NPC.cs 60712-60814. */
TG_HD static int tg_c_drop_money(tg_sim_t *sim, tg_npc_t *npc, const tg_player_t *pl);

/* loot.c drop_item_box: Item.NewItem plus CommonCode.ModifyItemDropFromNPC
 * (gel takes the slime's color, CommonCode.cs 112). */
TG_HD static int tg_c_drop_item_box(tg_sim_t *sim, tg_npc_t *npc, int32_t x, int32_t y, int32_t w,
                                    int32_t h, int32_t type, int32_t stack, int32_t pfix)
{
    int32_t slot = -1;
    int rc = tg_item_new_item(sim, x, y, w, h, type, stack, pfix, &slot);
    if (rc != TG_OK)
        return rc;
    if (type == 23 && npc->type == 1 && npc->net_id != -1 && npc->net_id != -2
        && npc->net_id != -5 && npc->net_id != -6) {
        if (slot >= 0 && slot < TG_ITEM_CAP)
            sim->items[slot].color = npc->color;
    }
    return TG_OK;
}

/* CommonCode.DropItem from the NPC hitbox center, pfix -1, loot.c 339
 * drop_item_from_npc: npc.Hitbox is the int rectangle, so the center is
 * (int)X + w / 2f. */
TG_HD static int tg_c_drop_item_from_npc(tg_sim_t *sim, tg_npc_t *npc, int32_t type, int32_t stack)
{
    int32_t x = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.x) + (float)npc->width / 2.0f);
    int32_t y = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.y) + (float)npc->height / 2.0f);
    return tg_c_drop_item_box(sim, npc, x, y, 0, 0, type, stack, -1);
}

/* Item.NewItem((int)position.X, (int)position.Y, width, height, type,
 * stack), pfix 0: loot.c drop_item_npc_rect (money, hearts, stars). */
TG_HD static int tg_c_drop_item_npc_rect(tg_sim_t *sim, tg_npc_t *npc, int32_t type, int32_t stack)
{
    return tg_c_drop_item_box(sim, npc, tr_f32_to_i32(npc->position.x),
                              tr_f32_to_i32(npc->position.y), npc->width, npc->height, type,
                              stack, 0);
}

/* NPCLoot_DropMoney, loot.c drop_money / NPC.cs 60712-60814. */
TG_HD static int tg_c_drop_money(tg_sim_t *sim, tg_npc_t *npc, const tg_player_t *pl)
{
    float num = 0.0f;
    float luck;
    int num2 = 1;
    int i;
    int rc;

    luck = pl->luck;
    if ((float)tr_rng_next_double(&sim->main_rand, 60717u) < fabsf(luck))
        num2 = 2;
    for (i = 0; i < num2; i++) {
        float num3 = npc->value;
        if (npc->midas)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 10, 51, 60723u) * 0.01f;
        num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 76, 60725u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 2, 60726u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 5, 11, 60727u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 4, 60729u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 10, 21, 60730u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 8, 60732u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 15, 31, 60733u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 16, 60735u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 20, 41, 60736u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 32, 60738u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 25, 51, 60739u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 64, 60741u) == 0)
            num3 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, 50, 101, 60742u) * 0.01f;
        if (sim->world.blood_moon)
            num3 *= 1.0f + (float)tr_rng_next_max(&sim->main_rand, 101, 60745u) * 0.01f;
        if (i == 0)
            num = num3;
        else if (luck < 0.0f) {
            if (num3 < num)
                num = num3;
        } else if (num3 > num) {
            num = num3;
        }
    }
    num += (float)npc->extra_value;
    while (tr_f32_to_i32(num) > 0) {
        if (num > 1000000.0f) {
            int32_t num4 = tr_f32_to_i32(num / 1000000.0f);
            int32_t num5;
            if (num4 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60763u) == 0)
                num4 /= tr_rng_next_max(&sim->main_rand, 3, 60764u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60766u) == 0)
                num4 /= tr_rng_next_max(&sim->main_rand, 3, 60767u) + 1;
            num5 = num4;
            while (num5 > 999) {
                num5 -= 999;
                rc = tg_c_drop_item_npc_rect(sim, npc, 74, 999);
                if (rc != TG_OK)
                    return rc;
            }
            num -= (float)(1000000 * num4);
            rc = tg_c_drop_item_npc_rect(sim, npc, 74, num5);
            if (rc != TG_OK)
                return rc;
        } else if (num > 10000.0f) {
            int32_t num6 = tr_f32_to_i32(num / 10000.0f);
            if (num6 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60780u) == 0)
                num6 /= tr_rng_next_max(&sim->main_rand, 3, 60781u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60783u) == 0)
                num6 /= tr_rng_next_max(&sim->main_rand, 3, 60784u) + 1;
            num -= (float)(10000 * num6);
            rc = tg_c_drop_item_npc_rect(sim, npc, 73, num6);
            if (rc != TG_OK)
                return rc;
        } else if (num > 100.0f) {
            int32_t num7 = tr_f32_to_i32(num / 100.0f);
            if (num7 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60791u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60791u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60794u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60795u) + 1;
            num -= (float)(100 * num7);
            rc = tg_c_drop_item_npc_rect(sim, npc, 72, num7);
            if (rc != TG_OK)
                return rc;
        } else {
            int32_t num8 = tr_f32_to_i32(num);
            if (num8 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60802u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 3, 60803u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60806u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 4, 60807u) + 1;
            if (num8 < 1)
                num8 = 1;
            num -= (float)num8;
            rc = tg_c_drop_item_npc_rect(sim, npc, 71, num8);
            if (rc != TG_OK)
                return rc;
        }
    }
    return TG_OK;
}

/* Player.FindClosest, loot.c 244. */
TG_HD static int32_t tg_c_find_closest(const tg_sim_t *sim, float px, float py, int32_t width,
                                       int32_t height)
{
    int32_t result = 0;
    int32_t i;
    float best = -1.0f;
    float cx = px + (float)(width / 2);
    float cy = py + (float)(height / 2);

    for (i = 0; i < sim->player_count && i < 255; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < sim->player_count && i < 255; i++) {
        const tg_player_t *p = &sim->players[i];
        float d;
        float dy;
        if (!p->active || p->dead)
            continue;
        d = p->position.x + (float)(p->width / 2) - cx;
        if (d < 0.0f)
            d = -d;
        dy = p->position.y + (float)(p->height / 2) - cy;
        if (dy < 0.0f)
            dy = -dy;
        d += dy;
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

/* NPCLoot, loot.c 1642 / NPC.cs 60119, for the slime (drop row 1:
 * MechBossSpawners, SlimeBody, 19 ItemDropWithCondition rules, Gel 1-2,
 * DropBasedOnExpertMode Slime Staff). */
TG_HD static int tg_c_npc_loot(tg_sim_t *sim, tg_npc_t *npc)
{
    const tg_player_t *pl;
    int32_t closest;
    int32_t roll;
    int rc;

    if (sim->world.net_mode == 1)
        return TG_OK;
    /* getGoodWorld && !downedBoss3 types 31/294/296/295/32/34/71: not 1. */
    closest = tg_c_find_closest(sim, npc->position.x, npc->position.y, npc->width, npc->height);
    if (closest != 0)
        return TG_UNPORTED(sim, 60124);
    pl = &sim->players[closest];
    if (npc->real_life >= 0)
        return TG_UNPORTED(sim, 60910);
    if (sim->world.my_player >= 0 && sim->world.my_player < 256
        && npc->player_interaction[sim->world.my_player]) {
        int32_t banner_npc_id;
        int32_t banner_id;
        int excluded;

        /* CountKillForBannersAndDropThem NPC.cs 60868-60900. */
        banner_npc_id = npc->net_id >= -10 ? npc->net_id : npc->type;
        banner_id = tg_c_npc_to_banner(banner_npc_id);
        if (banner_id == -2)
            return TG_UNPORTED(sim, 1897);
        /* NPC.ExcludedFromDeathTally NPC.cs 60854 (loot.c 136). */
        if (npc->net_id < 0)
            excluded = npc->net_id == -5 ? 1 : (npc->net_id == -1);
        else if (tg_c_combat_npc(npc->net_id))
            excluded = 0; /* ProjectileNPC / PositiveNPCTypesExcluded false (parity.c checks) */
        else
            return TG_UNPORTED(sim, 60854);
        if (banner_id > 0 && !excluded) {
            int32_t item;
            int32_t need;

            if (banner_id >= 688)
                return TG_UNPORTED(sim, 60874);
            sim->world.npc_kill_count[banner_id]++;
            item = tg_c_banner_to_item(banner_id);
            need = tg_c_kills_to_banner(item);
            if (need < 0)
                return TG_UNPORTED(sim, 1850);
            if (need > 0 && sim->world.npc_kill_count[banner_id] % need == 0 && banner_id > 0) {
                int32_t who = npc->last_interaction;
                int32_t x;
                int32_t y;

                /* Announcement is presentation. NPC.cs 60880-60898. */
                if (who < 0 || who >= sim->player_count || !sim->players[who].active
                    || sim->players[who].dead)
                    who = tg_c_find_closest(sim, npc->position.x, npc->position.y, npc->width,
                                            npc->height);
                if (who >= 0 && who < 255 && who < sim->player_count) {
                    x = tr_f32_to_i32(sim->players[who].position.x);
                    y = tr_f32_to_i32(sim->players[who].position.y);
                } else {
                    x = tr_f32_to_i32(npc->position.x);
                    y = tr_f32_to_i32(npc->position.y);
                }
                rc = tg_item_new_item(sim, x, y, npc->width, npc->height, item, 1, 0, NULL);
                if (rc != TG_OK)
                    return rc;
            }
        }
    }
    /* type 23 hardMode: not 1. */
    if (npc->spawned_from_statue)
        return TG_UNPORTED(sim, 60135);
    /* NPCLoot_DropItems NPC.cs 60177: GetRulesForNPCID(netID) falls back to
     * type for negative netIDs. */
    {
        int32_t row = npc->net_id;
        if (row < 0 || row >= 688)
            row = npc->type;
        if (!tg_c_combat_npc(row))
            return TG_UNPORTED(sim, 60187);
    }
    /* MechBossSpawnersDropRule.CanDrop needs value > 0 and hardMode. */
    if (npc->value > 0.0f && sim->world.hard_mode)
        return TG_UNPORTED(sim, 16);
    /* SlimeBodyItemDropRule, loot.c 992 / SlimeBodyItemDropRule.cs 15-30:
     * a type-1 slime carrying an item (ai[1]) drops it, pfix -1. */
    if (npc->type == 1 && npc->ai[1] > 0.0f && npc->ai[1] < (float)TG_ITEM_TYPES) {
        int32_t item_id = (int32_t)npc->ai[1];
        int32_t amin = 1;
        int32_t amax = 1;
        int32_t stack;
        switch (item_id) {
        case 8: amin = 5; amax = 10; break;
        case 166: amin = 2; amax = 6; break;
        case 965: amin = 20; amax = 45; break;
        case 71: amin = 50; amax = 99; break;
        case 72: amin = 20; amax = 99; break;
        case 73: amin = 1; amax = 2; break;
        case 4343: case 4344: amin = 2; amax = 5; break;
        /* ItemID.Sets.OreDropsFromSlime (ItemID.TML.cs 199): 3-13. */
        case 12: case 699: case 11: case 700: case 14: case 701: case 13: case 702:
            amin = 3; amax = 13; break;
        default: break;
        }
        stack = tr_rng_next_range(&sim->main_rand, amin, amax + 1, 27u);
        rc = tg_c_drop_item_from_npc(sim, npc, item_id, stack);
        if (rc != TG_OK)
            return rc;
    }
    /* Rules 23-41 (Halloween weapons, biome keys, goodie bag, present,
     * living flames, souls, pirate map, yoyos): every condition needs
     * hardMode, halloween, xMas or downedBoss3 (Conditions.cs; souls also
     * need hardMode, CannotDropSouls[1]). With all four false they do not
     * fill and draw nothing. */
    if (sim->world.hard_mode || sim->world.halloween || sim->world.x_mas
        || sim->world.npc_downed_boss3)
        return TG_UNPORTED(sim, 442);
    if (npc->type == 1) {
        /* Rule 42 CommonDrop Gel 1-2, CommonDrop.cs 32. */
        roll = tg_c_roll_luck(sim, pl, 1, 35u);
        if (roll < 1) {
            int32_t stack = tr_rng_next_range(&sim->main_rand, 1, 3, 36u);
            rc = tg_c_drop_item_from_npc(sim, npc, 23, stack);
            if (rc != TG_OK)
                return rc;
        }
        /* Rule 43 DropBasedOnExpertMode: Slime Staff 1309, 1/7000 expert,
         * 1/10000 normal. */
        roll = tg_c_roll_luck(sim, pl, tg_c_expert_mode(sim) ? 7000 : 10000, 35u);
        if (roll < 1) {
            (void)tr_rng_next_range(&sim->main_rand, 1, 2, 36u);
            return TG_UNPORTED(sim, 1309);
        }
    } else if (npc->type == 225) {
        /* Umbrella slime rules 5610-5611: CommonDrop Umbrella Hat 1243 1/45,
         * chained TryIfFailedRandomRoll to CommonDrop Gel 2-6. */
        roll = tg_c_roll_luck(sim, pl, 45, 35u);
        if (roll < 1) {
            int32_t stack = tr_rng_next_range(&sim->main_rand, 1, 2, 36u);
            rc = tg_c_drop_item_from_npc(sim, npc, 1243, stack);
            if (rc != TG_OK)
                return rc;
        } else {
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                int32_t stack = tr_rng_next_range(&sim->main_rand, 2, 7, 36u);
                rc = tg_c_drop_item_from_npc(sim, npc, 23, stack);
                if (rc != TG_OK)
                    return rc;
            }
        }
    } else if (npc->type == 224) {
        /* Flying fish rules 5586-5588: 4021 1/50 (NotFromStatue; statue
         * spawns fail closed above), 4057 1/100, Glowstick 282 1-4. */
        roll = tg_c_roll_luck(sim, pl, 50, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 4021, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        }
        roll = tg_c_roll_luck(sim, pl, 100, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 4057, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        }
        roll = tg_c_roll_luck(sim, pl, 1, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 282, tr_rng_next_range(&sim->main_rand, 1, 5, 36u));
            if (rc != TG_OK)
                return rc;
        }
    } else if (npc->type == 69) {
        /* Antlion rules 1731-1732: 4012 1/50 (NotFromStatue), Antlion
         * Mandible 323 1/3, 1-2. */
        roll = tg_c_roll_luck(sim, pl, 50, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 4012, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        }
        roll = tg_c_roll_luck(sim, pl, 3, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 323, tr_rng_next_range(&sim->main_rand, 1, 3, 36u));
            if (rc != TG_OK)
                return rc;
        }
    }
    /* The vulture (61) has only the global rules above. */
    /* DoDeathEvents NPC.cs 60414 (death_events.c 1137). */
    if (sim->world.slime_rain)
        return TG_UNPORTED(sim, 60319);
    if (npc->life_max > 100 && npc->value > 0.0f)
        return TG_UNPORTED(sim, 60307);
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 60418);
    if (npc->boss)
        return TG_UNPORTED(sim, 60197);
    rc = tg_c_drop_money(sim, npc, pl);
    if (rc != TG_OK)
        return rc;
    /* NPCLoot_DropCommonLifeAndMana NPC.cs 60699 (loot.c 1505).
     * NeverDropsResourcePickups[1] is false. */
    roll = tg_c_roll_luck(sim, pl, 6, 60701u);
    if (roll == 0 && npc->life_max > 1 && npc->damage > 0) {
        if (tr_rng_next_max(&sim->main_rand, 2, 60702u) == 0 && pl->stat_mana < pl->stat_mana_max2) {
            rc = tg_c_drop_item_npc_rect(sim, npc, 184, 1);
            if (rc != TG_OK)
                return rc;
        } else if (tr_rng_next_max(&sim->main_rand, 2, 60705u) == 0
                   && pl->stat_life < pl->stat_life_max2) {
            rc = tg_c_drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TG_OK)
                return rc;
        }
    }
    roll = tg_c_roll_luck(sim, pl, 2, 60708u);
    if (roll == 0 && npc->life_max > 1 && npc->damage > 0 && pl->stat_mana < pl->stat_mana_max2)
        return tg_c_drop_item_npc_rect(sim, npc, 184, 1);
    return TG_OK;
}

/* NPC.checkDead, loot.c 2128 / NPC.cs 59362. */
TG_HD static int tg_c_check_dead(tg_sim_t *sim, tg_npc_t *npc)
{
    int rc;

    if (!npc->active)
        return TG_OK;
    if (npc->real_life >= 0 && npc->real_life != npc->who_am_i)
        return TG_OK;
    if (npc->life > 0)
        return TG_OK;
    if (!tg_c_combat_npc(npc->type))
        return TG_UNPORTED(sim, 59367);
    if (npc->town_npc)
        return TG_UNPORTED(sim, 59449);
    sim->world.npc_no_spawn_cycle = 1;
    rc = tg_c_npc_loot(sim, npc);
    if (rc != TG_OK)
        return rc;
    npc->active = 0;
    /* DD2Event.CheckProgress / CheckProgressPumpkinMoon / FrostMoon. */
    if (sim->world.dd2_event_ongoing)
        return TG_UNPORTED(sim, 59548);
    if (sim->world.pumpkin_moon || sim->world.snow_moon)
        return TG_UNPORTED(sim, 59778);
    /* GetNPCInvasionGroup(1) is 0. */
    return TG_OK;
}

/* NPC.PlayerInteraction / ApplyInteraction, combat.c 967 / 333. */
TG_HD static int tg_c_player_interaction(tg_sim_t *sim, tg_npc_t *npc, int32_t player)
{
    if (npc->real_life >= 0)
        return TG_UNPORTED(sim, 61097);
    if (npc->last_interaction == player)
        return TG_OK;
    if (!tg_c_combat_npc(npc->type))
        return TG_UNPORTED(sim, 61029);
    npc->player_interaction[player] = 1u;
    if (player < 255)
        npc->last_interaction = player;
    return TG_OK;
}

/* NPC.StrikeNPC(HitInfo), combat.c 2316 / NPC.cs 65709. */
TG_HD static int tg_c_strike_npc(tg_sim_t *sim, tg_npc_t *npc, int32_t damage, int crit,
                                 int32_t hit_direction, float knockback,
                                 int no_player_interaction, int32_t *out_dealt)
{
    int flag;
    double num;
    int rc;

    *out_dealt = 0;
    flag = sim->world.net_mode == 0;
    flag = flag && !no_player_interaction;
    if (!npc->active || npc->life <= 0)
        return TG_OK;
    num = (double)damage;
    if (npc->life_max > 1) {
        /* CombatText.NewText draws, combat.c 310 / CombatText.cs 42-88. */
        if (sim->world.net_mode != 2) {
            int32_t xspan = tr_f64_to_i32((double)npc->width * 0.5);
            int32_t yspan = tr_f64_to_i32((double)npc->height * 0.5);
            (void)tr_rng_next_range(&sim->main_rand, -xspan, xspan + 1, 67u);
            (void)tr_rng_next_range(&sim->main_rand, -yspan, yspan + 1, 68u);
            if (crit)
                (void)tr_rng_next_range(&sim->main_rand, -25, 26, 84u);
        }
    }
    if (num < 1.0)
        return TG_OK;
    if (flag) {
        int32_t my = sim->world.my_player;
        if (my != 0)
            return TG_UNPORTED(sim, 65756);
        rc = tg_c_player_interaction(sim, npc, my);
        if (rc != TG_OK)
            return rc;
    }
    npc->just_hit = 1u;
    if (!tg_c_combat_npc(npc->type))
        return TG_UNPORTED(sim, 65759); /* type arms 438/379/371/346/184/535/185 */
    if (npc->town_npc)
        return TG_UNPORTED(sim, 65765);
    if (npc->ai_style == 8 || npc->ai_style == 97)
        return TG_UNPORTED(sim, 65786);
    if (!npc->immortal) {
        if (npc->real_life >= 0)
            return TG_UNPORTED(sim, 65835);
        npc->life -= (int32_t)num;
    }
    if (knockback > 0.0f) {
        float num3 = knockback;
        int32_t num8;

        if (num3 > 8.0f) {
            float num4 = num3 - 8.0f;
            num4 *= 0.9f;
            num3 = 8.0f + num4;
        }
        if (num3 > 10.0f) {
            float num5 = num3 - 10.0f;
            num5 *= 0.8f;
            num3 = 10.0f + num5;
        }
        if (num3 > 12.0f) {
            float num6 = num3 - 12.0f;
            num6 *= 0.7f;
            num3 = 12.0f + num6;
        }
        if (num3 > 14.0f) {
            float num7 = num3 - 14.0f;
            num7 *= 0.6f;
            num3 = 14.0f + num7;
        }
        if (num3 > 16.0f)
            num3 = 16.0f;
        if (crit)
            num3 *= 1.4f;
        num8 = (int32_t)num * 10;
        if (num8 > npc->life_max) {
            if (hit_direction < 0 && npc->velocity.x > 0.0f - num3) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= num3;
                npc->velocity.x -= num3;
                if (npc->velocity.x < 0.0f - num3)
                    npc->velocity.x = 0.0f - num3;
            } else if (hit_direction > 0 && npc->velocity.x < num3) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x += num3;
                npc->velocity.x += num3;
                if (npc->velocity.x > num3)
                    npc->velocity.x = num3;
            }
            num3 = npc->no_gravity ? (num3 * -0.5f) : (num3 * -0.75f);
            if (npc->velocity.y > num3) {
                npc->velocity.y += num3;
                if (npc->velocity.y < num3)
                    npc->velocity.y = num3;
            }
        } else {
            if (!npc->no_gravity)
                npc->velocity.y = (0.0f - num3) * 0.75f * npc->knock_back_resist;
            else
                npc->velocity.y = (0.0f - num3) * 0.5f * npc->knock_back_resist;
            npc->velocity.x = num3 * (float)hit_direction * npc->knock_back_resist;
        }
    }
    rc = tg_c_hit_effect(sim, npc, hit_direction, (double)damage);
    if (rc != TG_OK)
        return rc;
    rc = tg_c_check_dead(sim, npc);
    if (rc != TG_OK)
        return rc;
    *out_dealt = (int32_t)num;
    return TG_OK;
}

/* Projectile.CanHitWithMeleeWeapon, combat.c 66 / Projectile.cs 10146. */
TG_HD static int tg_c_can_hit_with_melee_weapon(const tg_sim_t *sim, const tg_projectile_t *proj,
                                                const tg_npc_t *npc)
{
    const tg_player_t *p;
    float pcx, pcy, ncx, ncy, ox, oy, dx, dy, dist;

    if (proj->owner != 0)
        return 0;
    p = &sim->players[0];
    pcx = p->position.x + (float)(p->width / 2);
    pcy = p->position.y + (float)(p->height / 2);
    ncx = npc->position.x + (float)(npc->width / 2);
    ncy = npc->position.y + (float)(npc->height / 2);
    dx = pcx - ncx;
    dy = pcy - ncy;
    dist = (float)sqrt((double)dx * (double)dx + (double)dy * (double)dy);
    if (dist > proj->owner_hit_check_distance)
        return 0;
    if (tg_collision_can_hit(sim, p->position.x, p->position.y, p->width, p->height,
                             npc->position.x, npc->position.y, npc->width, npc->height))
        return 1;
    ox = pcx + (float)(p->direction * p->width / 2);
    oy = pcy + p->grav_dir * (float)(-p->height) / 3.0f;
    if (tg_collision_can_hit_line(sim, ox, oy, 0, 0, ncx, ncy + (float)(-npc->height / 3), 0, 0))
        return 1;
    if (tg_collision_can_hit_line(sim, ox, oy, 0, 0, ncx, ncy, 0, 0))
        return 1;
    return tg_collision_can_hit_line(sim, ox, pcy, 0, 0, ncx, ncy + (float)(npc->height / 3), 0, 0);
}

/* Utils.RotatedBy, center default. Utils.cs 966-974 (combat.c rotate_by). */
TG_HD static inline void tg_c_rotate_by(float x, float y, float radians, float *ox, float *oy)
{
    float c = (float)cos((double)radians);
    float sn = (float)sin((double)radians);
    *ox = x * c - y * sn;
    *oy = x * sn + y * c;
}

/* Collision.CheckAABBvLineCollision width overload, Collision.cs 224-310
 * (combat.c aabb_v_line_width). */
TG_HD static int tg_c_aabb_v_line_width(float ox, float oy, float ow, float oh, float lsx, float lsy,
                                        float lex, float ley, float line_width)
{
    float num = line_width * 0.5f;
    float px = lsx;
    float py = lsy;
    float dw = lex - lsx;
    float dh = ley - lsy;
    float ax[4];
    float ay[4];
    float vx;
    float vy;
    float num2;
    float num3;
    float cp;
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
    if (!(ox < px + dw && oy < py + dh && ox + ow > px && oy + oh > py))
        return 0;
    vx = ox - lsx;
    vy = oy - lsy;
    num2 = sqrtf((lex - lsx) * (lex - lsx) + (ley - lsy) * (ley - lsy));
    num3 = (float)atan2((double)(ley - lsy), (double)(lex - lsx));
    tg_c_rotate_by(vx, vy, 0.0f - num3, &ax[0], &ay[0]);
    tg_c_rotate_by(vx + ow, vy, 0.0f - num3, &ax[1], &ay[1]);
    tg_c_rotate_by(vx + ow, vy + oh, 0.0f - num3, &ax[2], &ay[2]);
    tg_c_rotate_by(vx, vy + oh, 0.0f - num3, &ax[3], &ay[3]);
    cp = num2;
    result = 0;
    for (i = 0; i < 4; i++) {
        if (fabsf(ay[i]) < num && ax[i] < cp && ax[i] >= 0.0f) {
            cp = ax[i];
            result = 1;
        }
    }
    for (i = 0; i < 4; i++) {
        int j = (i + 1) % 4;
        float e1x = num2;
        float e2x = ax[j] - ax[i];
        float e2y = ay[j] - ay[i];
        float d;
        float t;
        float u;
        d = e1x * e2y;
        if (d != 0.0f) {
            float wx = ax[i];
            float wy = ay[i] - num;
            t = (wx * e2y - wy * e2x) / d;
            if (t >= 0.0f && t <= 1.0f) {
                u = (wx * 0.0f - wy * e1x) / d;
                if (u >= 0.0f && u <= 1.0f) {
                    result = 1;
                    if (t * e1x < cp)
                        cp = t * e1x;
                }
            }
            wy = ay[i] - (0.0f - num);
            t = (wx * e2y - wy * e2x) / d;
            if (t >= 0.0f && t <= 1.0f) {
                u = (wx * 0.0f - wy * e1x) / d;
                if (u >= 0.0f && u <= 1.0f) {
                    result = 1;
                    if (t * e1x < cp)
                        cp = t * e1x;
                }
            }
        }
    }
    (void)cp;
    return result;
}

/* Projectile.Colliding for shortswords, Projectile.cs 12415-12466
 * (combat.c 3663): myRect.Intersects(npc.getRect()) first, then
 * CheckAABBvLineCollision(Center, Center + velocity * 6, 10 * scale)
 * against the int NPC rectangle. The projectile hitbox is
 * Damage_GetHitbox, no inflate for 938. */
TG_HD static int tg_c_colliding_rapier(const tg_projectile_t *proj, const tg_npc_t *npc)
{
    int32_t nx = tr_f32_to_i32(npc->position.x);
    int32_t ny = tr_f32_to_i32(npc->position.y);
    float cx;
    float cy;
    if (tg_c_rect_intersects(tr_f32_to_i32(proj->position.x), tr_f32_to_i32(proj->position.y),
                             proj->width, proj->height, nx, ny, npc->width, npc->height))
        return 1;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    return tg_c_aabb_v_line_width((float)nx, (float)ny, (float)npc->width, (float)npc->height, cx,
                                  cy, cx + proj->velocity.x * 6.0f, cy + proj->velocity.y * 6.0f,
                                  10.0f * proj->scale);
}

/* apply_hit, combat.c 2743 / Projectile.cs 10385-11479, for the stab
 * (938: melee, friendly, penetrate -1, no local / static immunity). */
TG_HD static int tg_c_apply_hit(tg_sim_t *sim, tg_projectile_t *proj, tg_npc_t *npc, int32_t i,
                                int *flag4)
{
    tg_player_t *pl;
    int32_t owner;
    int flag;
    int crit;
    int rc;
    int32_t dealt;
    int32_t hit_damage = 1;
    float hit_knockback = 0.0f;
    int32_t hit_dir = 0;
    int32_t banner;
    float luck;
    float num3;

    (void)flag4;
    owner = proj->owner;
    if (owner != 0)
        return TG_UNPORTED(sim, 10310);
    pl = &sim->players[owner];
    flag = !proj->npc_proj && !proj->trap;
    if (!tg_c_combat_npc(npc->type))
        return TG_UNPORTED(sim, 10385);
    if (npc->reflects_projectiles)
        return TG_UNPORTED(sim, 10471);
    crit = 0;
    if (flag) {
        if (tr_rng_next_max(&sim->main_rand, 100, 10628u) < proj->crit)
            crit = 1;
    }
    {
        float scaling = 0.0f;

        /* minion / sentry tag arms: 938 is neither. */
        if (flag && pl->parry_damage_buff)
            return TG_UNPORTED(sim, 10753); /* melee parry: ClearBuff(198) */
        num3 = proj->knock_back;
        if (flag) {
            /* NextVector2FromRectangle, Projectile.cs 10769. */
            (void)tr_rng_next_double(&sim->main_rand, 761u);
            (void)tr_rng_next_double(&sim->main_rand, 761u);
        }
        banner = tg_c_npc_to_banner(npc->net_id >= -10 ? npc->net_id : npc->type);
        if (banner == -2)
            return TG_UNPORTED(sim, 1897);
        if (banner < 0)
            return TG_UNPORTED(sim, 1897);
        if (flag && banner >= 0) {
            int32_t my = sim->world.my_player;
            if (my == 0)
                sim->players[my].last_creature_hit = banner;
            else
                return TG_UNPORTED(sim, 10777);
        }
        luck = flag ? pl->luck : 0.0f;
        /* HitModifiers.GetDamage / ToHitInfo, combat.c 2561. */
        {
            float damage;
            float defense;
            float damage_reduction;
            float flat_bonus;
            float armor_pen;
            int32_t varied;

            damage = (float)proj->damage;
            damage += 0.0f + scaling * damage;
            flat_bonus = 0.0f;
            defense = 0.0f;
            if (npc->defense >= 0)
                defense += (float)npc->defense;
            else
                flat_bonus += (float)(-npc->defense);
            if (npc->ichor)
                defense -= 15.0f;
            if (npc->betsys_curse)
                defense -= 40.0f;
            damage += flat_bonus;
            varied = tg_c_damage_var(sim, damage, 15, luck);
            damage = (float)varied;
            if (defense < 0.0f)
                defense = 0.0f;
            armor_pen = (float)proj->armor_penetration;
            if (armor_pen < 0.0f)
                armor_pen = 0.0f;
            defense = defense - armor_pen;
            if (defense < 0.0f)
                defense = 0.0f;
            damage_reduction = defense * 0.5f;
            damage = damage - damage_reduction;
            if (damage < 1.0f)
                damage = 1.0f;
            if (crit)
                damage = damage * 2.0f;
            damage *= npc->taken_damage_multiplier;
            varied = tr_f32_to_i32(damage);
            if (varied < 1)
                varied = 1;
            hit_damage = varied;
            if (npc->knock_back_resist == 0.0f) {
                hit_knockback = 0.0f;
            } else {
                hit_knockback = (num3 + (npc->on_fire2 ? 0.1f : 0.0f)) * npc->knock_back_resist;
                if (hit_knockback < 0.0f)
                    hit_knockback = 0.0f;
            }
            hit_dir = proj->direction;
        }
    }
    /* Projectile.StatusNPC, combat.c 2637: 938 counts as melee. */
    if (pl->melee_enchant > 0 && !proj->no_enchantments)
        return TG_UNPORTED(sim, 9430);
    if (!proj->npc_proj && pl->frost_burn && !proj->no_enchantments)
        return TG_UNPORTED(sim, 9639);
    if (pl->magma_stone && !proj->no_enchantments)
        return TG_UNPORTED(sim, 9642);
    /* Player.OnHit, melee_hit.c 1778 / Player.cs 4905. */
    if (flag && npc->life > 5) {
        if (sim->world.my_player == pl->who_am_i) {
            if (pl->on_hit_titanium_storm || pl->on_hit_dodge || pl->on_hit_regen
                || pl->stardust_minion || pl->on_hit_petal || pl->crystal_leaf)
                return TG_UNPORTED(sim, 4914);
        }
    }
    rc = tg_c_strike_npc(sim, npc, hit_damage, crit, hit_dir, hit_knockback, !flag, &dealt);
    if (rc != TG_OK)
        return rc;
    if (flag && pl->acc_dream_catcher)
        return TG_UNPORTED(sim, 11211);
    if (flag && !npc->immortal) {
        if (pl->has_lucky_coin && npc->value > 0.0f)
            return TG_UNPORTED(sim, 11233);
        if (dealt > 0 && npc->life_max > 5 && proj->friendly && !proj->hostile
            && proj->ai_style != 59) {
            if (pl->ghost_heal || pl->ghost_hurt || (pl->set_nebula && proj->ai_style == 0))
                return TG_UNPORTED(sim, 11258);
            if (pl->beetle_offense)
                return TG_UNPORTED(sim, 11280);
        }
    }
    if (sim->world.net_mode != 0)
        return TG_UNPORTED(sim, 11331);
    /* Immunity, Projectile.cs 11347-11479. */
    if (proj->uses_id_static_npc_immunity)
        return TG_UNPORTED(sim, 11347);
    if (proj->uses_local_npc_immunity && proj->local_npc_hit_cooldown != -2) {
        npc->immune[owner] = 0;
        proj->local_npc_immunity[i] = proj->local_npc_hit_cooldown;
    } else if (proj->penetrate != 1 || proj->applies_immunity_time_on_single_hits) {
        npc->immune[owner] = 10;
    }
    if (proj->penetrate > 0) {
        proj->penetrate--;
        if (proj->penetrate == 0) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (proj->stops_dealing_damage_after_penetrate_hits) {
                proj->penetrate = -1;
                proj->damage = 0;
            }
            *flag4 = 0;
        }
    }
    proj->num_hits++;
    if (proj->uses_owner_melee_hit_cd && flag && owner < 255 && i >= 0 && i < 200)
        pl->melee_npc_hit_cooldown[i] = pl->item_animation;
    return TG_OK;
}

/* tr_npc_combat_projectile_damage_npcs, combat.c 3075 / Projectile.cs
 * 10209-10324 (caller gated owner == myPlayer && damage > 0). */
TG_HD static int tg_c_projectile_damage_npcs(tg_sim_t *sim, tg_projectile_t *proj)
{
    int32_t i;
    int32_t owner;
    int flag;
    int flag2;
    int flag4;
    int rc;

    /* Damage_GetHitbox (no inflate for 938) is only read by the plain
     * rectangle test; rapiers use Colliding below. */
    owner = proj->owner;
    if (owner != 0)
        return TG_UNPORTED(sim, 10310);
    flag = !proj->npc_proj && !proj->trap;
    flag2 = proj->uses_owner_melee_hit_cd && flag && owner < 255;
    if (proj->damage <= 0)
        return TG_OK;
    flag4 = 1;
    for (i = 0; i < 200 && flag4; i++) {
        tg_npc_t *npc;
        int flag5;
        int flag6;
        int flag8;

        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        if (proj->uses_id_static_npc_immunity)
            return TG_UNPORTED(sim, 10316);
        flag5 = (!proj->uses_local_npc_immunity)
            || (proj->uses_local_npc_immunity && proj->local_npc_immunity[i] == 0);
        if (flag2 && sim->players[owner].melee_npc_hit_cooldown[i] > 0)
            flag5 = 0;
        /* ZappingJellyfish is false for the slime; other types fail closed
         * below if they would be hit. */
        if (!(!npc->dont_take_damage && flag5) || (npc->ai_style == 112 && npc->ai[2] > 1.0f))
            continue;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        flag6 = !npc->friendly;
        if (npc->type == 22 && sim->players[owner].kill_guide)
            flag6 = 1;
        if (npc->type == 54 && sim->players[owner].kill_clothier)
            flag6 = 1;
        /* CanNPCBeHitByPlayerOrPlayerProjectile: CountsAsCritter[1] false;
         * critters fail closed at the hit test. */
        if (!((proj->friendly && flag6) || (proj->hostile && npc->friendly
                                            && !npc->dont_take_damage_from_hostiles))) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        flag8 = proj->max_penetrate == 1 && !proj->uses_local_npc_immunity
            && !proj->uses_id_static_npc_immunity;
        if (!(owner < 0 || npc->immune[owner] == 0 || flag8)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if ((npc->trap_immune && proj->trap) || (npc->immortal && proj->npc_proj)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        /* Reordered, same result: the rapier hitbox test and CanHit are both
         * pure, and when the hitbox misses every path below continues
         * (type 414 aside), so test the cheap hitbox before the tile
         * ray-walks of CanHitWithMeleeWeapon. */
        if (npc->type != 414 && !tg_c_colliding_rapier(proj, npc)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if (!(npc->no_tile_collide || !proj->owner_hit_check
              || tg_c_can_hit_with_melee_weapon(sim, proj, npc))) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if (npc->type == 414)
            return TG_UNPORTED(sim, 10356);
        /* ProjectileID 802/842/938-945 are rapiers. */
        if (!tg_c_colliding_rapier(proj, npc)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if (!tg_c_combat_npc(npc->type))
            return TG_UNPORTED(sim, 10387); /* critter / jellyfish / other types */
        rc = tg_c_apply_hit(sim, proj, npc, i, &flag4);
        if (rc != TG_OK)
            return rc;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    /* Projectile.cs 11622-11629: PvP other players. netMode 0 has one. */
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* Projectile update (938)                                              */
/* ------------------------------------------------------------------ */

TG_HD static inline int tg_c_tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

/* DelegateMethods.CutTiles, projectile_update.c 3838: 1 continue, 0 stop,
 * -1 a cuttable tile (cut-ignore lists and KillTile are not ported). */
TG_HD static int tg_c_plot_cut_one(const tg_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;

    if (x < 1 || y < 1 || x >= sim->world.max_tiles_x - 1 || y >= sim->world.max_tiles_y - 1)
        return 0;
    if (!tg_c_tile_in_world(w, x, y))
        return 0;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (t >= 699 || !sim->world.tile_cut[t])
        return 1;
    return -1;
}

TG_HD static inline void tg_c_swap_i32(int32_t *a, int32_t *b)
{
    int32_t t = *a;
    *a = *b;
    *b = t;
}

/* Utils.PlotLine, projectile_update.c 3867. */
TG_HD static int tg_c_plot_line_cut(const tg_sim_t *sim, int32_t x0, int32_t y0, int32_t x1,
                                    int32_t y1)
{
    int flag;
    int32_t num, num2, num3, num4, num5, num6, i;
    int pr;

    if (x0 == x1 && y0 == y1)
        return tg_c_plot_cut_one(sim, x0, y0);
    flag = tg_cq_abs_i32(y1 - y0) > tg_cq_abs_i32(x1 - x0);
    if (flag) {
        tg_c_swap_i32(&x0, &y0);
        tg_c_swap_i32(&x1, &y1);
    }
    num = tg_cq_abs_i32(x1 - x0);
    num2 = tg_cq_abs_i32(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag)
            pr = tg_c_plot_cut_one(sim, num4, i);
        else
            pr = tg_c_plot_cut_one(sim, i, num4);
        if (pr <= 0)
            return pr;
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (flag)
            pr = tg_c_plot_cut_one(sim, num4, i);
        else
            pr = tg_c_plot_cut_one(sim, i, num4);
        if (pr <= 0)
            return pr;
        num3 += num;
    }
    return 1;
}

TG_HD static inline int32_t tg_c_to_tile_coord_d(double v)
{
    return tr_f64_to_i32(v) >> 4;
}

/* Utils.PlotTileLine, projectile_update.c 3920. Returns -1 when a
 * cuttable tile would be cut. */
TG_HD static int tg_c_plot_tile_line_seg(const tg_sim_t *sim, double sx, double sy, double ex,
                                         double ey, double width)
{
    double num, dx, dy, len, ux, uy, px, py;
    int32_t p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y;
    int32_t minx, miny, maxx, maxy, x0, y0, x1, y1;
    int flag;
    int32_t n, n2, n3, n4, n5, n6, i;
    int pr;

    num = width / 2.0;
    dx = ex - sx;
    dy = ey - sy;
    len = sqrt(dx * dx + dy * dy);
    if (!(len > 0.0) || len != len) {
        p2x = tg_c_to_tile_coord_d(sx);
        p2y = tg_c_to_tile_coord_d(sy);
        minx = 0 - p2x;
        miny = 0 - p2y;
        maxx = 0 - p2x;
        maxy = 0 - p2y;
        pr = tg_c_plot_line_cut(sim, p2x + minx, p2y + miny, p2x + maxx, p2y + maxy);
        return pr < 0 ? -1 : 0;
    }
    ux = dx / len;
    uy = dy / len;
    px = (0.0 - uy) * num;
    py = ux * num;
    p0x = tg_c_to_tile_coord_d(sx - px);
    p0y = tg_c_to_tile_coord_d(sy - py);
    p1x = tg_c_to_tile_coord_d(sx + px);
    p1y = tg_c_to_tile_coord_d(sy + py);
    p2x = tg_c_to_tile_coord_d(sx);
    p2y = tg_c_to_tile_coord_d(sy);
    p3x = tg_c_to_tile_coord_d(ex);
    p3y = tg_c_to_tile_coord_d(ey);
    minx = p0x - p2x;
    miny = p0y - p2y;
    maxx = p1x - p2x;
    maxy = p1y - p2y;
    x0 = p2x;
    y0 = p2y;
    x1 = p3x;
    y1 = p3y;
    if (x0 == x1 && y0 == y1) {
        pr = tg_c_plot_line_cut(sim, x0 + minx, y0 + miny, x0 + maxx, y0 + maxy);
        return pr < 0 ? -1 : 0;
    }
    flag = tg_cq_abs_i32(y1 - y0) > tg_cq_abs_i32(x1 - x0);
    if (flag) {
        tg_c_swap_i32(&x0, &y0);
        tg_c_swap_i32(&x1, &y1);
    }
    n = tg_cq_abs_i32(x1 - x0);
    n2 = tg_cq_abs_i32(y1 - y0);
    n3 = n / 2;
    n4 = y0;
    n5 = (x0 < x1) ? 1 : -1;
    n6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += n5) {
        int32_t px0;
        int32_t py0;
        if (flag) {
            px0 = n4;
            py0 = i;
        } else {
            px0 = i;
            py0 = n4;
        }
        pr = tg_c_plot_line_cut(sim, px0 + minx, py0 + miny, px0 + maxx, py0 + maxy);
        if (pr < 0)
            return -1;
        if (pr == 0)
            return 0;
        n3 -= n2;
        if (n3 >= 0)
            continue;
        n4 += n6;
        n3 += n;
    }
    return 0;
}

/* Projectile.CutTiles for style 161, projectile_update.c 4069 / 4109
 * (Projectile.cs 12076). */
TG_HD static int tg_c_cut_tiles_938(tg_sim_t *sim, tg_projectile_t *proj)
{
    float vx = proj->velocity.x;
    float vy = proj->velocity.y;
    float len;
    float scale;
    float cx;
    float cy;

    len = (float)sqrt((double)vx * (double)vx + (double)vy * (double)vy);
    if (len == 0.0f) {
        vx = 0.0f;
        vy = -1.0f;
    } else {
        vx /= len;
        vy /= len;
    }
    scale = proj->scale;
    if (scale == 0.0f)
        scale = 1.0f;
    cx = proj->position.x + (float)(proj->width / 2);
    cy = proj->position.y + (float)(proj->height / 2);
    if (tg_c_plot_tile_line_seg(sim, (double)cx, (double)cy, (double)(cx + vx * 10.0f * scale),
                                (double)(cy + vy * 10.0f * scale), (double)(10.0f * scale)) < 0)
        return TG_UNPORTED(sim, 12076);
    return TG_OK;
}

/* Projectile.Damage, projectile_update.c 4213 / Projectile.cs 10185. */
TG_HD static int tg_c_projectile_damage(tg_sim_t *sim, tg_projectile_t *proj)
{
    int rc;

    /* Type / style skip lists do not include 938. */
    if (proj->friendly && proj->owner == sim->world.my_player && !proj->npc_proj) {
        /* BombsHurtPlayers: aiStyle 16 / Explosive only. */
        if (!proj->minion) {
            rc = tg_c_cut_tiles_938(sim, proj);
            if (rc != TG_OK)
                return rc;
        }
    }
    if (proj->owner == sim->world.my_player && proj->damage > 0) {
        rc = tg_c_projectile_damage_npcs(sim, proj);
        if (rc != TG_OK)
            return rc;
    }
    /* Hostile player arm: 938 is not hostile. */
    if (proj->hostile)
        return TG_UNPORTED(sim, 11767);
    return TG_OK;
}

/* Utils.GetLerpValue clamped, ai_style_161.c 35. */
TG_HD static float tg_c_lerp161(float from, float to, float t)
{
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

/* Projectile.AI_161_RapierStabs, ai_style_161.c 116 / Projectile.cs 34144. */
TG_HD static int tg_c_ai_161(tg_sim_t *sim, tg_projectile_t *proj)
{
    tg_player_t *pl;
    float mx;
    float my;
    float opacity;
    float a;
    const float k_pi = (float)3.14159265358979323846;

    if (proj->owner != 0)
        return TG_UNPORTED(sim, 34146);
    pl = &sim->players[0];
    proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
        + k_pi / 2.0f;
    proj->ai[0] += 1.0f;
    opacity = tg_c_lerp161(0.0f, 7.0f, proj->ai[0]) * tg_c_lerp161(16.0f, 12.0f, proj->ai[0]);
    a = (1.0f - opacity) * 255.0f;
    if (a < 0.0f)
        a = 0.0f;
    if (a > 255.0f)
        a = 255.0f;
    proj->alpha = tr_f32_to_i32(a);
    /* MountedCenter (no hitbox offset) and RotatedRelativePoint identity. */
    mx = pl->position.x + (float)(pl->width / 2);
    my = pl->position.y + 21.0f;
    if (pl->full_rotation != 0.0f)
        return TG_UNPORTED(sim, 34151);
    if (pl->sleeping.is_sleeping)
        return TG_UNPORTED(sim, 34151);
    /* sitting: the arena never sits (no tile interaction); not kept. */
    if (pl->portable_stool_info.is_in_use)
        return TG_UNPORTED(sim, 34151);
    proj->position.x = mx + proj->velocity.x * (proj->ai[0] - 1.0f) - (float)(proj->width / 2);
    proj->position.y = my + proj->velocity.y * (proj->ai[0] - 1.0f) - (float)(proj->height / 2);
    proj->sprite_direction = (proj->velocity.x < 0.0f) ? -1 : 1;
    if (proj->ai[0] >= 16.0f)
        return tg_projectile_kill(sim, proj);
    pl->held_proj = proj->who_am_i;
    return TG_OK;
}

/* Projectile wet-transition splashes (projectile_update.c
 * splash_dummy_writes, Projectile.cs 13149-13285): ten NewDust on the slim
 * pool with the slot writes. Shimmer splashes fail closed on screen and
 * keep their color draws off screen. */
TG_HD static int tg_c_proj_splash(tg_sim_t *sim, tg_projectile_t *proj, int shimmer, int lava,
                                  int honey, uint32_t site)
{
    float sx = proj->position.x - 6.0f;
    float sy = proj->position.y + (float)(proj->height / 2) - 8.0f;
    int32_t dtype;
    float dy;
    int n;

    if (shimmer) {
        if (site == 13263u)
            sy = proj->position.y + (float)(proj->height / 2);
        if (tg_c_dust_on_screen(sim, sx, sy))
            return TG_UNPORTED(sim, site);
        for (n = 0; n < 10; n++)
            (void)tr_rng_next_max(&sim->main_rand, 6, site == 13150u ? 13158u : 13232u);
        return TG_OK;
    }
    if (lava) {
        dtype = 35;
        dy = 1.5f;
    } else if (honey) {
        dtype = 152;
        dy = 1.0f;
    } else {
        /* Dust.dustWater Dust.cs 375-404. */
        switch (sim->world.water_style) {
        case 2: dtype = 98; break;
        case 3: dtype = 99; break;
        case 4: dtype = 100; break;
        case 5: dtype = 101; break;
        case 6: dtype = 102; break;
        case 7: dtype = 103; break;
        case 8: dtype = 104; break;
        case 9: dtype = 105; break;
        case 10: dtype = 123; break;
        case 12: dtype = 288; break;
        default: dtype = 33; break;
        }
        dy = 4.0f;
        if (site == 13263u)
            sy = proj->position.y + (float)(proj->height / 2);
    }
    for (n = 0; n < 10; n++) {
        int32_t ds = TG_DUST_DUMMY;
        tg_dust_t *d;
        int rc = tg_dust_new(sim, sx, sy, proj->width + 12, 24, dtype, 0.0f, 0.0f, 0, 1.0f, &ds);
        if (rc != TG_OK)
            return rc;
        d = tg_dust_at(sim, ds);
        if (!d)
            continue;
        d->vy -= dy;
        d->vx *= 2.5f;
        d->scale = 1.3f;
        d->alpha = 100;
        d->no_gravity = 1;
    }
    return TG_OK;
}

/* wet_section, projectile_update.c 5387 / Projectile.cs 13102-13297. */
TG_HD static int tg_c_proj_wet_section(tg_sim_t *sim, tg_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int flag;
    int flag2;
    int rc;

    if (proj->ignore_water)
        return TG_OK;
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    flag = tr_collision_lava_collision(&ctx, pos, proj->width, proj->height);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    flag2 = tr_collision_wet_collision(&ctx, pos, proj->width, proj->height);
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    if (flag)
        proj->lava_wet = 1;
    if (sim->world.collision_honey)
        proj->honey_wet = 1;
    if (sim->world.collision_shimmer)
        proj->shimmer_wet = 1;
    /* Types 85/15/188/2/34/80 arms: not 938. */
    if (flag2) {
        if (proj->wet_count == 0 && !proj->wet) {
            if (proj->shimmer_wet)
                rc = tg_c_proj_splash(sim, proj, 1, 0, 0, 13150u);
            else
                rc = tg_c_proj_splash(sim, proj, 0, flag, proj->honey_wet, 13188u);
            if (rc != TG_OK)
                return rc;
        }
        proj->wet = 1;
    } else if (proj->wet) {
        proj->wet = 0;
        if (proj->wet_count == 0) {
            proj->wet_count = 10;
            if (proj->shimmer_wet)
                rc = tg_c_proj_splash(sim, proj, 1, 0, 0, 13224u);
            else
                rc = tg_c_proj_splash(sim, proj, 0, proj->lava_wet, proj->honey_wet,
                                      proj->lava_wet ? 13276u : 13263u);
            if (rc != TG_OK)
                return rc;
        }
    }
    if (!proj->wet) {
        proj->lava_wet = 0;
        proj->honey_wet = 0;
        proj->shimmer_wet = 0;
    }
    if (proj->wet_count > 0)
        proj->wet_count--;
    return TG_OK;
}

/* post_ai, projectile_update.c 5732 / Projectile.cs 13091-13497, for 938. */
TG_HD static int tg_c_proj_post_ai(tg_sim_t *sim, tg_projectile_t *proj, tr_tick_vec2_t wet_velocity,
                                   int *stop_update)
{
    int rc;

    *stop_update = 0;
    /* ShouldUseWindPhysics: WindPhysicsImmunity[938] null, aiStyle 161 not
     * in the wind list. */
    if (proj->owner < 255) {
        if (proj->owner == 0 && !sim->players[0].active) {
            rc = tg_projectile_kill(sim, proj);
            if (rc != TG_OK)
                return rc;
        } else if (proj->owner != 0) {
            return TG_UNPORTED(sim, 13093);
        }
    }
    rc = tg_c_proj_wet_section(sim, proj);
    if (rc != TG_OK)
        return rc;
    /* Projectile.Shimmer: aiStyle 161 matches no arm (projectile_update.c 5611). */
    proj->old_position = proj->position;
    proj->old_direction = proj->direction;
    /* HandleMovement Projectile.cs 13654: tileCollide is false for 938,
     * ForcePlateDetection null, so only UpdatePosition runs. */
    if (proj->tile_collide)
        return TG_UNPORTED(sim, 13656);
    if (proj->wet) {
        proj->position.x += wet_velocity.x;
        proj->position.y += wet_velocity.y;
    } else {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
    }
    /* AutomaticallyChangesDirection: aiStyle 161. */
    if (!proj->manual_direction_change) {
        if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        else
            proj->direction = 1;
    }
    if (!proj->active) {
        *stop_update = 1;
        return TG_OK;
    }
    if (!proj->npc_proj && proj->friendly) {
        if (proj->owner == 0 && sim->players[0].magic_quiver && proj->extra_updates < 1
            && proj->arrow)
            proj->extra_updates = 1;
    }
    rc = tg_c_projectile_damage(sim, proj);
    if (rc != TG_OK)
        return rc;
    /* TrailingMode[938] is -1; IsADD2Turret false. */
    proj->time_left--;
    if (proj->time_left <= 0) {
        rc = tg_projectile_kill(sim, proj);
        if (rc != TG_OK)
            return rc;
    }
    if (proj->penetrate == 0) {
        rc = tg_projectile_kill(sim, proj);
        if (rc != TG_OK)
            return rc;
    }
    if (!proj->active || proj->owner != sim->world.my_player)
        return TG_OK;
    if (proj->net_update2)
        proj->net_update = 1;
    if (!proj->active)
        proj->net_spam = 0;
    if (proj->net_update) {
        if (proj->net_spam < 60) {
            proj->net_spam += 5;
            proj->net_update2 = 0;
        } else {
            proj->net_update2 = 1;
        }
    }
    if (proj->net_spam > 0)
        proj->net_spam--;
    return TG_OK;
}

/* tr_tick_phase_run(sim, "projectile", slot): tr_tick_phase_projectile /
 * update_one, projectile_update.c 6101-6273 (Projectile.Update
 * Projectile.cs 12986-13500). */
TG_HD static int tg_phase_projectile(tg_sim_t *sim, int32_t slot)
{
    tg_projectile_t *proj;
    int rc;

    if (slot >= sim->projectile_count)
        return TG_OK;
    proj = &sim->projectiles[slot];
    if (!proj->active)
        return TG_OK;
    if (proj->type != TG_PROJ_COPPER_STAB || proj->ai_style != 161)
        return TG_UNPORTED(sim, 16716);
    if (sim->world.net_mode != 0)
        return TG_UNPORTED(sim, 12991);
    proj->num_updates = proj->extra_updates;
    while (proj->num_updates >= 0) {
        tr_tick_vec2_t wet_velocity;
        int j;
        int stop_update = 0;

        proj->num_updates--;
        if (proj->position.x <= sim->world.left_world
            || proj->position.x + (float)proj->width >= sim->world.right_world
            || proj->position.y <= sim->world.top_world
            || proj->position.y + (float)proj->height >= sim->world.bottom_world) {
            proj->active = 0;
            return TG_OK;
        }
        if (!proj->no_enchantment_visuals && !proj->npc_proj) {
            /* EmitEnchantmentVisualsAt Projectile.cs 13543 (in-world tick). */
            const tg_player_t *pl;
            if (proj->owner != 0)
                return TG_UNPORTED(sim, 13543);
            pl = &sim->players[0];
            if (pl->frost_burn || pl->magma_stone || pl->melee_enchant > 0)
                return TG_UNPORTED(sim, 13545);
        }
        if (proj->minion || proj->sentry)
            return TG_UNPORTED(sim, 13016);
        {
            float num3 = 1.0f + (proj->velocity.x < 0.0f ? -proj->velocity.x : proj->velocity.x) / 3.0f;
            if (proj->gfx_off_y > 0.0f) {
                proj->gfx_off_y -= num3 * proj->step_speed;
                if (proj->gfx_off_y < 0.0f)
                    proj->gfx_off_y = 0.0f;
            } else if (proj->gfx_off_y < 0.0f) {
                proj->gfx_off_y += num3 * proj->step_speed;
                if (proj->gfx_off_y > 0.0f)
                    proj->gfx_off_y = 0.0f;
            }
            if (proj->gfx_off_y > 16.0f)
                proj->gfx_off_y = 16.0f;
            if (proj->gfx_off_y < -16.0f)
                proj->gfx_off_y = -16.0f;
        }
        wet_velocity = proj->velocity;
        proj->old_velocity = proj->velocity;
        proj->who_am_i = slot;
        if (proj->sound_delay > 0)
            proj->sound_delay--;
        proj->net_update = 0;
        /* Decay loops over 255 players and 200 NPC slots. Both arrays are
         * sparse (player 0; NPC slots below the cap) and every other index
         * stays 0 (tg_sparse_ok), so decaying the stored entries is the
         * same loop. */
        for (j = 0; j < (int32_t)(sizeof(proj->player_immune.v) / sizeof(proj->player_immune.v[0])); j++) {
            if (proj->player_immune.v[j] > 0)
                proj->player_immune.v[j]--;
        }
        if (proj->uses_local_npc_immunity) {
            for (j = 0; j < (int32_t)(sizeof(proj->local_npc_immunity.v) / sizeof(proj->local_npc_immunity.v[0])); j++) {
                if (proj->local_npc_immunity.v[j] > 0)
                    proj->local_npc_immunity.v[j]--;
            }
        }
        rc = tg_c_ai_161(sim, proj);
        if (rc != TG_OK)
            return rc;
        rc = tg_c_proj_post_ai(sim, proj, wet_velocity, &stop_update);
        if (rc != TG_OK)
            return rc;
        if (stop_update)
            return TG_OK;
    }
    proj->net_update = 0;
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* Player.ItemCheck (Copper Shortsword, or an empty hand)               */
/* ------------------------------------------------------------------ */

/* Item.IsAir, item_check.c 81. */
TG_HD static inline int tg_c_item_is_air(const tg_item_t *it)
{
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

/* Items whose ItemCheck path is ported: the shortsword and an empty slot.
 * Both have ItemID.Sets.Torches / Glowsticks / IsFood / IsAKite /
 * CatchingTool / IsRangedSpecialistWeapon / UsesBetterMeleeItemLocation
 * false, DrinkParticleColors absent, UseLimitPerAnimation null and
 * UseTurnOnAnimationStart false (generated item_sets / item_defaults). */
TG_HD static inline int tg_c_item_check_ported(int32_t type)
{
    return type == 0 || type == TG_ITEM_COPPER_SHORTSWORD;
}

/* attack_speed.c (lifted into arena_player_gen.inc, included after this
 * file): CombinedHooks use time and animation with the player's attack
 * speed. */
namespace tgl_attack_speed {
TG_HD static float tr_player_total_use_speed_multiplier(tg_sim_t *sim, const tg_player_t *p,
                                                        const tg_item_t *it);
TG_HD static int32_t tr_player_total_use_time(tg_sim_t *sim, const tg_player_t *p, float use_time,
                                              const tg_item_t *it);
TG_HD static int32_t tr_player_total_animation_time(tg_sim_t *sim, const tg_player_t *p,
                                                    float use_animation, const tg_item_t *it);
}
using tgl_attack_speed::tr_player_total_use_speed_multiplier;
using tgl_attack_speed::tr_player_total_use_time;
using tgl_attack_speed::tr_player_total_animation_time;

/* Player.ApplyItemTime, item_check.c 158 / item_shoot.c 424. */
TG_HD static inline void tg_c_apply_item_time(tg_sim_t *sim, tg_player_t *p, const tg_item_t *it)
{
    int32_t frames = tr_player_total_use_time(sim, p, (float)it->use_time, it);
    p->item_time = frames;
    p->item_time_max = frames;
}

/* FNA Vector2.Length / Normalize, item_shoot.c 452 / 458. */
TG_HD static inline float tg_c_vec_len_fna(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

/* Player.ItemCheck_Shoot, item_shoot.c 955 / Player.cs 39260, for the
 * shortsword (useAmmo 0, shoot 938, useStyle 13). */
TG_HD static int tg_c_item_check_shoot(tg_sim_t *sim, tg_player_t *p, tg_item_t *sitem,
                                       int32_t weapon_damage)
{
    int32_t proj_to_shoot;
    float speed;
    int32_t damage;
    float knock_back;
    float point_x;
    float point_y;
    float num2;
    float num3;
    float num4;
    int32_t slot = 0;
    int rc;

    if (sitem->type != TG_ITEM_COPPER_SHORTSWORD)
        return TG_UNPORTED(sim, 39548);
    proj_to_shoot = sitem->shoot;
    speed = sitem->shoot_speed;
    /* DamageClass of 3507 is MeleeNoSpeed (3): no melee-speed scaling and
     * not ThrowingDamageClass. Player.cs 39268-39272. */
    damage = weapon_damage;
    knock_back = sitem->knock_back;
    if (sitem->use_ammo > 0)
        return TG_UNPORTED(sim, 39276); /* PickAmmo */
    /* GunProj[3507] false; not a coin; type-specific remaps do not apply. */
    if (p->who_am_i != sim->world.my_player)
        return TG_UNPORTED(sim, 39320);
    if (knock_back < 0.0f)
        knock_back = 0.0f;
    tg_c_apply_item_time(sim, p, sitem);
    /* MountedCenter, item_shoot.c 537 (no mount: hitbox 0; stool offset). */
    {
        float hitbox = 0.0f;
        if (p->mount.active)
            return TG_UNPORTED(sim, 2241);
        if (p->portable_stool_info.is_in_use)
            hitbox = (float)(p->portable_stool_info.height_boost
                             - p->portable_stool_info.visual_y_offset);
        point_x = p->position.x + (float)(p->width / 2);
        point_y = p->position.y + 21.0f + hitbox;
    }
    /* RotatedRelativePoint addGfxOffY, item_shoot.c 559. fullRotation is 0,
     * so RotatedBy uses cos 0 = 1 and sin 0 = 0 exactly. */
    {
        float vx;
        float vy;
        float v2x;
        float v2y;
        float posx;
        float posy;
        const float c = 1.0f;
        const float s = 0.0f;
        int32_t num2i;

        if (p->full_rotation != 0.0f)
            return TG_UNPORTED(sim, 2945);
        if (p->sleeping.is_sleeping)
            return TG_UNPORTED(sim, 2953);
        vx = p->position.x + (float)(p->width / 2);
        vy = p->position.y + (float)p->height + p->gfx_off_y;
        num2i = 0 / 2 + 4; /* Mount.PlayerOffset is 0 without a mount */
        v2x = 0.0f;
        v2y = (float)(-num2i);
        {
            float rx = 0.0f;
            float ry = (float)num2i;
            float nx = rx * c - ry * s;
            float ny = rx * s + ry * c;
            v2x += nx;
            v2y += ny;
        }
        posx = point_x;
        posy = point_y + p->gfx_off_y;
        {
            float dx = posx - vx;
            float dy = posy - vy;
            float nx = dx * c - dy * s;
            float ny = dx * s + dy * c;
            point_x = vx + nx + v2x;
            point_y = vy + ny + v2y;
        }
        /* sitting offsets: the arena never sits; not kept. */
    }
    /* ChangePlayerDirectionOnShoot restores false: the aim vector feeds
     * only ChangeDir, so it is not computed. */
    num2 = (float)sim->world.mouse_x + sim->world.screen_position.x - point_x;
    num3 = (float)sim->world.mouse_y + sim->world.screen_position.y - point_y;
    if (p->grav_dir == -1.0f)
        return TG_UNPORTED(sim, 39440);
    num4 = tg_c_vec_len_fna(num2, num3);
    if (((num2 != num2) && (num3 != num3)) || (num2 == 0.0f && num3 == 0.0f)) {
        num2 = (float)p->direction;
        num3 = 0.0f;
        num4 = speed;
    } else {
        num4 = speed / num4;
    }
    num2 *= num4;
    num3 *= num4;
    /* useStyle 13, Player.cs 39540. */
    p->item_rotation = (float)atan2((double)(num3 * (float)p->direction),
                                    (double)(num2 * (float)p->direction))
        - p->full_rotation;
    /* spawn_one, item_shoot.c 641: NewProjectile then ApplyStatsFromSource. */
    rc = tg_projectile_new(sim, point_x, point_y, num2, num3, proj_to_shoot, damage, knock_back,
                           p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TG_OK)
        return rc;
    {
        tg_projectile_t *proj = &sim->projectiles[slot];
        /* GetWeaponCrit: MeleeNoSpeed adds 4. item_shoot.c 96. */
        float crit = (float)sitem->crit + 4.0f;
        proj->crit += tr_f32_to_i32(crit + 5.0e-6f);
        proj->armor_penetration += sitem->armor_penetration;
        if (sitem->damage >= 0)
            proj->original_damage = sitem->damage;
    }
    /* post_spawn, item_shoot.c 870: no arm for 3507 / 938. */
    return TG_OK;
}

/* ItemCheck_OwnerOnlyCode, item_check.c 1991 / Player.cs 36234. */
TG_HD static int tg_c_owner_only_code(tg_sim_t *sim, tg_player_t *p, tg_item_t *it,
                                      int32_t weapon_damage)
{
    int flag = 1;
    int rc;

    /* Types 65/676/.../5451 flags and UseLimitPerAnimation: not ported
     * types. Turret / minion alt features need altFunctionUse 2. */
    if (p->alt_function_use == 2 && it->shoot > 0)
        return TG_UNPORTED(sim, 41124);
    {
        int flag2 = (p->item_animation > 0 && p->item_time == 0 && flag) ? 1 : 0;
        if (it->shoots_every_use)
            flag2 = (p->item_animation == p->item_animation_max && p->item_animation > 0) ? 1 : 0;
        if (it->shoot > 0 && flag2) {
            rc = tg_c_item_check_shoot(sim, p, it, weapon_damage);
            if (rc != TG_OK)
                return rc;
        }
    }
    if (p->who_am_i != sim->world.my_player)
        return TG_OK;
    /* UseWiringTools / UseLawnMower: type-gated. */
    /* PlayInstruments Player.cs 38846: musicDist always written. */
    {
        float vx = p->position.x + (float)p->width * 0.5f;
        float vy = p->position.y + (float)p->height * 0.5f;
        float dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
        float dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
        /* num * num + num2 * num2 is a float sum before Math.Sqrt. */
        float dist = dx * dx + dy * dy;
        float denom = (float)sim->world.screen_height / 1.0f;
        dist = (float)sqrt((double)dist);
        dist /= denom / 2.0f;
        if (dist > 1.0f)
            dist = 1.0f;
        p->music_dist = dist;
        /* instrument types 507/508/1305/4057/4372/4715/4673: not ported types. */
    }
    /* UseBuckets: type-gated. */
    if (!p->channel) {
        p->tool_time = p->item_time;
    } else {
        p->tool_time--;
        if (p->tool_time < 0) {
            int32_t t = it->use_time;
            if (t < 1)
                t = 1;
            p->tool_time = t;
        }
    }
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0)
        return TG_UNPORTED(sim, 36310); /* UseMiningTools */
    /* TeleportRod / LifeManaCrystals / EventItems / BossSpawners /
     * CombatBook: type-gated. PlaceThing Player.cs 32716 (item_place.c 1724):
     * paint tools, LockChest, tiles and walls are type/createTile gated. */
    if (p->item_time == 0)
        p->dont_consume_wand = 0;
    if (it->create_tile >= 0 || it->create_wall >= 0 || it->make_npc > 0)
        return TG_UNPORTED(sim, 32716);
    if ((it->damage < 0 || it->type <= 0 || it->no_melee) || p->item_animation <= 0)
        return TG_OK;
    return TG_UNPORTED(sim, 36353); /* melee swing: no_melee is set for 3507 */
}

/* use_style.c (lifted into arena_player_gen.inc, included after this file
 * by arena_player_full.h). */
namespace tgl_use_style {
TG_HD static int tr_item_get_draw_hitbox(tg_sim_t *sim, int32_t type, int32_t *w, int32_t *h);
TG_HD static int tr_player_apply_use_style(tg_sim_t *sim, tg_player_t *p, const tg_item_t *it,
                                           int32_t fw, int32_t fh, float mount_offset);
TG_HD static int tr_player_apply_hold_style(tg_sim_t *sim, tg_player_t *p, const tg_item_t *it,
                                            int32_t fw, int32_t fh, float mount_offset);
}
using tgl_use_style::tr_item_get_draw_hitbox;
using tgl_use_style::tr_player_apply_use_style;
using tgl_use_style::tr_player_apply_hold_style;

/* tr_tick_player_item_check / item_check_inner, item_check.c 2420-2937
 * (Player.ItemCheck Player.cs 35545). */
TG_HD static int tg_item_check(tg_sim_t *sim, int32_t slot)
{
    tg_player_t *p;
    tg_item_t *item;
    int32_t weapon_damage;
    int can_use;
    int auto_reuse;
    float mount_offset = 0.0f;
    const tg_item_t *item2;
    int32_t draw_w = 0;
    int32_t draw_h = 0;

    if (slot != 0 || sim->world.my_player != 0)
        return TG_UNPORTED(sim, 35545);
    p = &sim->players[slot];
    /* Player.CCed Player.cs 2321. */
    if (p->frozen || p->webbed || p->stoned) {
        p->channel = 0;
        p->item_animation = 0;
        p->item_animation_max = 0;
        return TG_OK;
    }
    if (p->selected_item < 0 || p->selected_item >= TG_INVENTORY)
        return TG_UNPORTED(sim, 35562);
    item = &p->inventory[p->selected_item];
    if (!tg_c_item_check_ported(item->type))
        return TG_UNPORTED(sim, 35562);
    /* HeightOffsetHitboxCenter (item_check.c 2349): it feeds the use and
     * hold styles. */
    if (p->mount.active)
        return TG_UNPORTED(sim, 2241);
    if (p->portable_stool_info.is_in_use)
        mount_offset = (float)(p->portable_stool_info.height_boost
                               - p->portable_stool_info.visual_y_offset);
    /* Fishing cursor icon Player.cs 35571 (fishing.c 1822): acts only on a
     * stacked fishing pole; `new Item()` air has fishingPole 1, stack 0. */
    if (item->fishing_pole > 0 && item->stack > 0)
        return TG_UNPORTED(sim, 35571);
    /* DecrementItemAnimation / DecrementItemTime Player.cs 35744-35756.
     * EmitMaxManaEffect is for types 65/724/989/1226. */
    if (p->item_animation > 0)
        p->item_animation--;
    if (p->item_time > 0)
        p->item_time--;
    /* ReuseDelayAndAnimationStart / SmartSelectLookup Player.cs 35650 / 14802. */
    if (p->item_animation == 0 && p->reuse_delay == 0
        && (!p->control_use_item || p->select_item_on_next_use)) {
        int32_t old_select;

        p->select_item_on_next_use = 0;
        old_select = p->selected_item;
        if (p->selected_item != 58) {
            if (p->mouse_interface)
                p->control_torch = 0;
            if (p->control_torch && p->item_animation == 0) {
                return TG_UNPORTED(sim, 14812);
            } else if (p->non_torch > -1 && p->item_animation == 0) {
                p->selected_item = p->non_torch;
                p->non_torch = -1;
            }
        }
        if (p->selected_item != old_select) {
            if (p->selected_item < 0 || p->selected_item >= TG_INVENTORY)
                return TG_UNPORTED(sim, 35562);
            item = &p->inventory[p->selected_item];
            if (!tg_c_item_check_ported(item->type))
                return TG_UNPORTED(sim, 35562);
            p->release_use_item = 1;
            p->item_time = 0;
            p->item_time_max = 0;
        }
    }
    /* ItemCheck_HandleMount: no mount. */
    /* GetWeaponDamage Player.cs 43705: no ammo-class zeroing for useAmmo 0. */
    weapon_damage = tr_f32_to_i32((float)item->damage + 5.0e-6f);
    if (weapon_damage < 0)
        weapon_damage = 0;
    if (item->use_ammo != 0)
        return TG_UNPORTED(sim, 43742);
    /* CanAutoReuseItem Player.cs 43267. DamageClass of 3507 counts as
     * melee (auto-reuse glove); the empty hand does not. */
    auto_reuse = 0;
    if (item->auto_reuse)
        auto_reuse = 1;
    else {
        if (p->auto_reuse_glove && item->type == TG_ITEM_COPPER_SHORTSWORD)
            auto_reuse = 1;
        if (p->auto_reuse_all_weapons && item->damage > 0 && (!item->channel || !p->channel))
            auto_reuse = 1;
    }
    if (auto_reuse)
        p->release_use_item = 1;
    /* ItemCheck_HackHoldStyles Player.cs 43210 (fishing.c 1774). Slim
     * projectiles are all 938 (no bobbers). Neither item is a kite. */
    if (item->fishing_pole > 0)
        item->hold_style = 0;
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0) {
        p->item_animation = p->reuse_delay;
        p->item_time = p->reuse_delay;
        p->reuse_delay = 0;
    }
    if (p->item_animation == 0 && p->alt_function_use == 2)
        p->alt_function_use = 0;
    if (p->control_use_item && p->release_use_item && p->item_animation == 0
        && item->use_style != 0) {
        if (p->grav_dir == -1.0f)
            return TG_UNPORTED(sim, 286);
        if (p->alt_function_use == 1)
            p->alt_function_use = 2;
        if (item->shoot == 0)
            p->item_rotation = 0.0f;
        /* ItemCheck_CheckCanUse Player.cs 42657 (item_consume.c 824) for
         * the shortsword: every type / shoot arm is off; noItems clears it;
         * HasAmmo is true for useAmmo 0. */
        can_use = 0;
        if (!tg_c_item_is_air(item)) {
            int flag = 1;
            if (sim->world.dd2_event_ongoing)
                return TG_UNPORTED(sim, 35352);
            if (p->no_items)
                flag = 0;
            if (item->tile_wand > 0 || item->mana > 0 || item->potion)
                return TG_UNPORTED(sim, 42738);
            can_use = flag;
        }
        /* potion / mana buff / pet buffs (type switch) / mount: off. */
        if (item->mount_type != -1)
            return TG_UNPORTED(sim, 42401);
        if (can_use) {
            int32_t i;
            int32_t frames;
            float multiplier;

            /* ItemCheck_StartActualUse Player.cs 42426 (item_check.c 537). */
            if (item->pick > 0 || item->axe > 0 || item->hammer > 0)
                p->tool_time = 1;
            if (p->grappling[0] > -1) {
                p->pulley = 0;
                p->pulley_dir = 1;
            }
            if (p->grappling[0] > -1) {
                if (p->control_right)
                    p->direction = 1;
                else if (p->control_left)
                    p->direction = -1;
            }
            if (item->channel) {
                p->channel = 1;
                p->channel_shot_cache.projectile_type_expected = item->shoot;
            }
            p->attack_cd = 0;
            if (sim->world.my_player == p->who_am_i) {
                for (i = 0; i < 200; i++)
                    p->melee_npc_hit_cooldown[i] = 0;
            }
            if (item->create_tile >= 0)
                multiplier = p->tile_speed;
            else if (item->create_wall >= 0)
                multiplier = p->wall_speed;
            else
                multiplier = 1.0f;
            /* ApplyItemAnimation Player.cs 3109 / 3140 (item_check.c 645). */
            frames = tr_player_total_animation_time(sim, p, (float)item->use_animation * multiplier,
                                                    item);
            p->item_animation = frames;
            p->item_animation_max = frames;
            p->reuse_delay = tr_f32_to_i32((float)item->reuse_delay
                                           / tr_player_total_use_speed_multiplier(sim, p, item));
        }
    }
    if (!p->control_use_item)
        p->channel = 0;
    item2 = (p->item_animation > 0) ? &p->last_visualized_selected_item : item;
    /* Item.GetDrawHitbox(item2.type) Player.cs 35723 (use_style.c, lifted):
     * Rectangle.Empty under dedServ. */
    {
        int rc = tr_item_get_draw_hitbox(sim, item2->type, &draw_w, &draw_h);
        if (rc != TG_OK)
            return rc;
    }
    p->composite_front_arm.enabled = 0;
    p->composite_back_arm.enabled = 0;
    if (p->item_animation > 0) {
        if (item->mana > 0)
            return TG_UNPORTED(sim, 41749);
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
    {
        /* ItemCheck_ApplyUseStyle / ItemCheck_ApplyHoldStyle Player.cs
         * 41479-42420 (use_style.c, lifted). */
        int rc = p->item_animation > 0
            ? tr_player_apply_use_style(sim, p, item2, draw_w, draw_h, mount_offset)
            : tr_player_apply_hold_style(sim, p, item2, draw_w, draw_h, mount_offset);
        if (rc != TG_OK)
            return rc;
    }
    if (!p->just_dropped_an_item) {
        int rc;

        /* EmitHeldItemLight / EmitFoodParticles / EmitDrinkParticles:
         * torches, food and drinks only. */
        rc = tg_c_owner_only_code(sim, p, item, weapon_damage);
        if (rc != TG_OK)
            return rc;
        if (item->hair_dye >= 0 && p->item_time == 0 && p->item_animation > 0)
            return TG_UNPORTED(sim, 36122);
        if ((item->heal_life > 0 || item->heal_mana > 0) && p->item_time == 0
            && p->item_animation > 0)
            return TG_UNPORTED(sim, 36131);
        if (item->buff_type > 0 && p->item_time == 0 && p->item_animation > 0)
            return TG_UNPORTED(sim, 36136);
        if (p->who_am_i == sim->world.my_player) {
            /* lastVisualizedSelectedItem (item_check.c 2896): Item.IsNotTheSameAs
             * Item.cs 50709 compares netID, stack and prefix. */
            {
                const tg_item_t *lv = &p->last_visualized_selected_item;
                int not_same = (item->net_id == lv->net_id && item->stack == lv->stack)
                    ? (item->prefix != lv->prefix) : 1;
                if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                    || (!tg_c_item_is_air(item) && not_same))
                    p->last_visualized_selected_item = *item;
            }
            if (item->tile_wand > 0)
                return TG_UNPORTED(sim, 36127);
            /* ConsumeStack Player.cs 36142: shortsword is not consumable. */
            if (p->item_time_max != 0 && p->item_time == p->item_time_max && item->consumable)
                return TG_UNPORTED(sim, 36142);
        }
        if (item->stack <= 0 && p->item_animation == 0)
            tg_item_construct_new(item);
        if (p->selected_item == 58 && p->item_animation != 0)
            return TG_UNPORTED(sim, 36190);
    }
    if (p->item_animation == 0)
        p->just_dropped_an_item = 0;
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* Item slots (dropped gel)                                             */
/* ------------------------------------------------------------------ */

/* tick_in_world.c 386: Item.numberOfNewItems = 0 before the item slots. */
TG_HD static int tg_phase_before_items(tg_sim_t *sim)
{
    sim->world.item_number_of_new_items = 0;
    return TG_OK;
}

/* Item.CombineWithNearbyItems, item_update.c 209 / Item.cs 49973. */
TG_HD static void tg_c_combine_with_nearby(tg_sim_t *sim, int32_t my)
{
    tg_item_t *it = &sim->items[my];
    int32_t i;
    int32_t num2;

    if (!tg_item_can_combine_stack_in_world(it) || it->stack >= it->max_stack)
        return;
    for (i = my + 1; i < sim->item_count && i < TG_ITEM_CAP; i++) {
        tg_item_t *other = &sim->items[i];
        float num;
        int32_t transfer;
        if (!other->active || other->type != it->type || other->shimmered != it->shimmered
            || other->stack <= 0
            || other->player_index_the_item_is_reserved_for
                != it->player_index_the_item_is_reserved_for)
            continue;
        num = fabsf(it->position.x + (float)(it->width / 2)
                    - (other->position.x + (float)(other->width / 2)))
            + fabsf(it->position.y + (float)(it->height / 2)
                    - (other->position.y + (float)(other->height / 2)));
        num2 = 30;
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
            tg_item_set_defaults_zero(sim, other);
            other->active = 0;
        }
    }
}

TG_HD static inline void tg_c_item_ctx(const tg_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = (tr_world_t *)&sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* Liquid splash, item_liquids.c 131: dummy dust writes only; the shimmer
 * splash draws Next(6) ten times. */
TG_HD static void tg_c_item_splash(tg_sim_t *sim, const tg_item_t *it, int lava_flag, int leaving)
{
    int use_lava = leaving ? (it->lava_wet ? 1 : 0) : lava_flag;
    int k;
    if (use_lava)
        return;
    if (it->shimmer_wet) {
        for (k = 0; k < 10; k++)
            (void)tr_rng_next_max(&sim->main_rand, 6, 49709u);
    }
}

/* Item.MoveInWorld, item_update.c 1313 / Item.cs 49616-49868. */
TG_HD static int tg_c_item_move_in_world(tg_sim_t *sim, float gravity, float max_fall,
                                         tr_tick_vec2_t *wet_velocity, int32_t i)
{
    tg_item_t *it = &sim->items[i];
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec4_t slope;
    int lava;
    int wet_now;

    /* ItemNoGravity[23] false; not shimmered (checked by caller). */
    it->velocity.y += gravity;
    if (it->velocity.y > max_fall)
        it->velocity.y = max_fall;
    it->velocity.x *= 0.95f;
    if ((double)it->velocity.x < 0.1 && (double)it->velocity.x > -0.1)
        it->velocity.x = 0.0f;
    /* tr_item_liquids_detect, item_liquids.c 185. */
    tg_c_item_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    lava = tr_collision_lava_collision(&ctx, pos, it->width, it->height);
    if (lava)
        it->lava_wet = 1;
    tg_c_item_ctx(sim, &ctx);
    wet_now = tr_collision_wet_collision(&ctx, pos, it->width, it->height);
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    if (ctx.honey)
        it->honey_wet = 1;
    if (ctx.shimmer)
        it->shimmer_wet = 1;
    if (wet_now) {
        if (!it->wet) {
            if (it->wet_count == 0) {
                it->wet_count = 20;
                tg_c_item_splash(sim, it, lava, 0);
            }
            it->wet = 1;
        }
    } else if (it->wet) {
        it->wet = 0;
        if (it->wet_count == 0) {
            it->wet_count = 20;
            tg_c_item_splash(sim, it, lava, 1);
        }
    }
    if (!it->wet) {
        it->lava_wet = 0;
        it->honey_wet = 0;
        it->shimmer_wet = 0;
    }
    if (it->wet_count > 0)
        it->wet_count = (uint8_t)(it->wet_count - 1u);
    /* tr_item_liquids_clip, item_liquids.c 243. */
    tg_c_item_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    if (it->wet) {
        tr_vec2_t before = vel;
        tr_vec2_t clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height, 0, 0, 1);
        if (clipped.x != before.x)
            wet_velocity->x = clipped.x;
        if (clipped.y != before.y)
            wet_velocity->y = clipped.y;
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    } else {
        tr_vec2_t clipped = tr_collision_tile_collision(&ctx, pos, vel, it->width, it->height, 0, 0, 1);
        it->velocity.x = clipped.x;
        it->velocity.y = clipped.y;
    }
    tg_c_item_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    vel.x = it->velocity.x;
    vel.y = it->velocity.y;
    slope = tr_collision_slope_collision(&ctx, pos, vel, it->width, it->height, gravity, 0);
    it->position.x = slope.x;
    it->position.y = slope.y;
    it->velocity.x = slope.z;
    it->velocity.y = slope.w;
    /* Collision.StepConveyorBelt, item_update.c 1148: edge tiles; any
     * conveyor (421 / 422) tile fails closed. */
    {
        int32_t num, num2, num3, num4, num5, num6, x, n;
        const tr_world_t *w = &sim->ck->world;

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
        for (x = num; x <= num + num5; x++) {
            int k;
            if (n + 2 > 64)
                return TG_UNPORTED(sim, 2782);
            for (k = 0; k < 2; k++) {
                int32_t ty = k ? num2 + num6 : num2;
                if (tg_c_tile_in_world(w, x, ty)) {
                    size_t id = tr_tile_id(w, x, ty);
                    uint32_t bits = w->state[id].bits;
                    uint16_t type = w->tile_type[id];
                    if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED)
                        && (type == 421 || type == 422))
                        return TG_UNPORTED(sim, 2823);
                }
            }
            n += 2;
        }
        sim->world.collision_cache_for_conveyor_belts = n;
    }
    return TG_OK;
}

/* tr_tick_phase_run(sim, "item", slot): Item.UpdateItem, item_update.c
 * 1417 / Item.cs 49300-49473, for Gel. */
TG_HD static int tg_phase_item(tg_sim_t *sim, int32_t slot)
{
    const tg_item_def_t *def;
    tg_item_t *it;
    float gravity;
    float max_fall;
    tr_tick_vec2_t wet_velocity;
    int rc;

    if (slot >= sim->item_count)
        return TG_OK;
    it = &sim->items[slot];
    it->who_am_i = slot;
    if (sim->world.time_item_slot_cannot_be_reused_for[slot] > 0) {
        if (sim->world.net_mode == 2)
            return TG_UNPORTED(sim, 49304);
        sim->world.time_item_slot_cannot_be_reused_for[slot] = 0;
    }
    if (!it->active)
        return TG_OK;
    def = tg_item_def(sim, it->type);
    if (!def)
        return TG_UNPORTED(sim, 49300);
    if (sim->world.net_mode != 0)
        return TG_UNPORTED(sim, 49332);
    if (it->instanced) {
        it->keep_time = 6000;
        it->own_time = 0;
        it->no_grab_delay = 0;
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    }
    it->player_index_the_item_is_reserved_for = sim->world.my_player;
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
        if (it->shimmered)
            return TG_UNPORTED(sim, 49367);
        if (it->shimmer_wet && !it->shimmered) {
            return TG_UNPORTED(sim, 49543); /* Item.Shimmering */
        } else if (it->shimmer_time > 0.0f) {
            it->shimmer_time -= 0.01f;
            if (it->shimmer_time < 0.0f)
                it->shimmer_time = 0.0f;
        }
        if (it->shimmer_time == 0.0f) {
            /* TryCombiningIntoNearbyItems Item.cs 49524: not for coins or
             * NebulaPickup items. */
            if (it->player_index_the_item_is_reserved_for == sim->world.my_player
                && !tg_c_is_coin(it->type) && !def->nebula)
                tg_c_combine_with_nearby(sim, slot);
        }
        if (it->time_left_in_which_the_item_cannot_be_taken_by_enemies > 0)
            it->time_left_in_which_the_item_cannot_be_taken_by_enemies--;
        /* MonstersSpecial: types 89 / 3507 only (no def rows); lunch
         * money (GetPickedUpByMonsters_Money) is expert-only. */
        if (tg_c_expert_mode(sim) && tg_c_is_coin(it->type)
            && it->time_left_in_which_the_item_cannot_be_taken_by_enemies == 0)
            return TG_UNPORTED(sim, 49445);
        rc = tg_c_item_move_in_world(sim, gravity, max_fall, &wet_velocity, slot);
        if (rc != TG_OK)
            return rc;
        if (it->lava_wet)
            return TG_UNPORTED(sim, 49552); /* CheckLavaDeath */
        /* DespawnIfMeetingConditions: types 75 / 4143 / 3822 only. */
    } else {
        it->being_grabbed = 0;
    }
    /* UpdateItem_VisualEffects: the light-flicker types draw Next(90, 111);
     * no def-table type takes another drawing branch. */
    if (tg_c_visual_light_site(it->type) != 0u)
        (void)tr_rng_next_range(&sim->main_rand, 90, 111, tg_c_visual_light_site(it->type));
    if (it->time_since_item_spawned < 2147483547)
        it->time_since_item_spawned += def->decay;
    if (it->wet) {
        it->position.x += wet_velocity.x;
        it->position.y += wet_velocity.y;
    } else {
        it->position.x += it->velocity.x;
        it->position.y += it->velocity.y;
    }
    if (it->no_grab_delay > 0)
        it->no_grab_delay--;
    return TG_OK;
}

/* ------------------------------------------------------------------ */
/* Player.GrabItems                                                     */
/* ------------------------------------------------------------------ */

TG_HD static inline int tg_c_item_same(const tg_item_t *a, const tg_item_t *b)
{
    if (a->net_id == b->net_id)
        return a->type == b->type;
    return 0;
}

/* ItemLoader.TryStackItems, item_pickup.c 143. */
TG_HD static int tg_c_try_stack(tg_item_t *dest, tg_item_t *src)
{
    int32_t num;
    if (dest->prefix != src->prefix)
        return 0;
    num = src->stack;
    if (num > dest->max_stack - dest->stack)
        num = dest->max_stack - dest->stack;
    if (src->favorited) {
        dest->favorited = 1;
        src->favorited = 0;
    }
    if (dest->shop_custom_price != src->shop_custom_price)
        dest->shop_custom_price = 0;
    dest->stack += num;
    src->stack -= num;
    return 1;
}

/* Player.DoCoins, coins.c 51 / Player.cs 32376: a stack of 100 copper,
 * silver or gold turns into one coin of the next kind, merged into a
 * matching stack in slots 0-53 when one has room. */
TG_HD static int tg_c_do_coins(tg_sim_t *sim, tg_player_t *p, int32_t i)
{
    int32_t j;
    for (;;) {
        if (p->inventory[i].stack != 100
            || (p->inventory[i].type != 71 && p->inventory[i].type != 72
                && p->inventory[i].type != 73))
            return TG_OK;
        if (!tg_item_apply_defaults(sim, &p->inventory[i], p->inventory[i].type + 1))
            return TG_UNPORTED(sim, 32378);
        /* Item.SetDefaults netMode 0 (coins.c item_setdefaults_netmode). */
        p->inventory[i].player_index_the_item_is_reserved_for = sim->world.my_player;
        for (j = 0; j < 54; j++) {
            if (tg_c_item_same(&p->inventory[j], &p->inventory[i]) && j != i
                && p->inventory[j].type == p->inventory[i].type
                && p->inventory[j].stack < p->inventory[j].max_stack)
                break;
        }
        if (j == 54)
            return TG_OK;
        p->inventory[j].stack++;
        tg_item_set_defaults_zero(sim, &p->inventory[i]);
        p->inventory[i].player_index_the_item_is_reserved_for = sim->world.my_player;
        p->inventory[i].active = 0;
        /* Item.TurnToAir Item.cs 50735, fullReset false. */
        p->inventory[i].type = 0;
        p->inventory[i].stack = 0;
        p->inventory[i].prefix = 0;
        p->inventory[i].net_id = 0;
        p->inventory[i].dye = 0;
        p->inventory[i].shoot = 0;
        p->inventory[i].mount_type = -1;
        p->inventory[i].active = 0;
        i = j;
    }
}

TG_HD static inline int tg_c_can_slot_accept(const tg_item_t *slot, const tg_item_t *item)
{
    if (slot->type == 0)
        return 1;
    return slot->stack < slot->max_stack && tg_c_item_same(item, slot)
        && slot->prefix == item->prefix;
}

/* Item.FitsAmmoSlot / CanFillEmptyAmmoSlot, item_pickup.c 116 / 125. */
TG_HD static int tg_c_fits_ammo_slot(const tg_item_t *it)
{
    int paint = it->paint > 0 || it->paint_coating > 0;
    if ((it->type != 0 && it->ammo <= 0 && it->bait <= 0 && it->type != 530 && it->type != 849
         && !paint) || it->not_ammo)
        return it->type == 353;
    return 1;
}

TG_HD static int tg_c_can_fill_empty_ammo_slot(const tg_item_t *it)
{
    int paint = it->paint > 0 || it->paint_coating > 0;
    if (it->bait <= 0 && !paint && it->type != 353 && it->type != 849 && it->type != 169
        && it->type != 75 && it->type != 23 && it->type != 408 && it->type != 370
        && it->type != 1246)
        return !it->not_ammo;
    return 0;
}

/* GetItem_FillEmptyInventorySlot, item_pickup.c 398. 1 when placed. */
TG_HD static int tg_c_fill_empty(tg_sim_t *sim, tg_player_t *p, tg_item_t *it, int32_t i, int *rc)
{
    *rc = TG_OK;
    if (p->inventory[i].type != 0)
        return 0;
    it->shimmered = 0;
    p->inventory[i] = *it;
    *rc = tg_c_do_coins(sim, p, i);
    return 1;
}

/* CombatText.NewText, item_pickup.c 217 / CombatText.cs 42-68: two Next
 * draws on netMode 0; the text is presentation. */
TG_HD static void tg_c_combat_text(tg_sim_t *sim, const tg_player_t *p)
{
    int32_t xmin, xmax, ymin, ymax;
    if (sim->world.net_mode == 2)
        return;
    xmin = -(int32_t)((double)p->width * 0.5);
    xmax = (int32_t)((double)p->width * 0.5) + 1;
    ymin = -(int32_t)((double)p->height * 0.5);
    ymax = (int32_t)((double)p->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
}

/* Player.PickupItem / GetItem (PickupItemFromWorld), item_pickup.c 664 /
 * 553, Player.cs 28833 / 32475, for the def-table types: hearts heal 20
 * and stars give 100 mana (HealEffect / ManaEffect combat text), coins
 * fill the coin slots 50-53 first, everything else stacks or takes an
 * empty slot. Recipe.FindRecipes after a fill writes only the UI recipe
 * list. */
TG_HD static int tg_c_pickup_item(tg_sim_t *sim, tg_player_t *p, tg_item_t *it)
{
    const tg_item_def_t *def = tg_item_def(sim, it->type);
    int32_t i;
    int32_t num = 50;
    int32_t num2 = 0;
    int is_coin;
    int rc;

    if (!def)
        return TG_UNPORTED(sim, 28833);
    if (def->nebula)
        return TG_UNPORTED(sim, 28836);
    if (it->type == 58 || it->type == 1734 || it->type == 1867) {
        /* Player.Heal Player.cs 28887 then HealEffect 3173. */
        p->stat_life += 20;
        if (sim->world.my_player == p->who_am_i)
            tg_c_combat_text(sim, p);
        if (p->stat_life > p->stat_life_max2)
            p->stat_life = p->stat_life_max2;
        tg_item_construct_new(it);
        return TG_OK;
    }
    if (it->type == 184 || it->type == 1735 || it->type == 1868) {
        p->stat_mana += 100;
        if (sim->world.my_player == p->who_am_i)
            tg_c_combat_text(sim, p);
        if (p->stat_mana > p->stat_mana_max2)
            p->stat_mana = p->stat_mana_max2;
        tg_item_construct_new(it);
        return TG_OK;
    }
    if (it->type == 4143)
        return TG_UNPORTED(sim, 28905);
    if (it->no_grab_delay > 0)
        return TG_OK;
    if (it->unique_stack)
        return TG_UNPORTED(sim, 32480);
    is_coin = tg_c_is_coin(it->type);
    if (is_coin) {
        num2 = -4;
        num = 54;
    }
    if (tg_c_fits_ammo_slot(it)) {
        int emptied = 0;
        /* GetItem_FillIntoOccupiedSlot_Ammo Player.cs 32393. */
        for (i = 54; i < 58; i++) {
            tg_item_t *d = &p->inventory[i];
            if (d->type <= 0 || d->stack >= d->max_stack || !tg_c_item_same(it, d))
                continue;
            if (!tg_c_try_stack(d, it))
                continue;
            rc = tg_c_do_coins(sim, p, i);
            if (rc != TG_OK)
                return rc;
            if (it->stack <= 0) {
                emptied = 1;
                break;
            }
        }
        if (!emptied && tg_c_can_fill_empty_ammo_slot(it)) {
            for (i = 54; i < 58; i++) {
                if (tg_c_fill_empty(sim, p, it, i, &rc)) {
                    if (rc != TG_OK)
                        return rc;
                    emptied = 1;
                    break;
                }
            }
        }
        if (emptied || it->type == 0 || it->stack == 0) {
            tg_item_construct_new(it);
            return TG_OK;
        }
    }
    for (i = num2; i < 50; i++) {
        int32_t k = i < 0 ? 54 + i : i;
        tg_item_t *d = &p->inventory[k];
        if (!(d->type > 0 && d->stack < d->max_stack && tg_c_item_same(it, d)))
            continue;
        if (!tg_c_try_stack(d, it))
            continue;
        rc = tg_c_do_coins(sim, p, k);
        if (rc != TG_OK)
            return rc;
        if (it->stack <= 0) {
            tg_item_construct_new(it);
            return TG_OK;
        }
    }
    if (!is_coin && it->use_style != 0) {
        for (i = 0; i < 10; i++) {
            if (tg_c_fill_empty(sim, p, it, i, &rc)) {
                if (rc != TG_OK)
                    return rc;
                tg_item_construct_new(it);
                return TG_OK;
            }
        }
    }
    if (it->favorited) {
        for (i = 0; i < num; i++) {
            if (tg_c_fill_empty(sim, p, it, i, &rc)) {
                if (rc != TG_OK)
                    return rc;
                tg_item_construct_new(it);
                return TG_OK;
            }
        }
    } else {
        for (i = num - 1; i >= 0; i--) {
            if (tg_c_fill_empty(sim, p, it, i, &rc)) {
                if (rc != TG_OK)
                    return rc;
                tg_item_construct_new(it);
                return TG_OK;
            }
        }
    }
    if (p->void_vault_info.value & 1u)
        return TG_UNPORTED(sim, 32533);
    return TG_OK;
}

/* Player.ItemSpace, item_pickup.c 298 / Player.cs 32298. */
TG_HD static int tg_c_item_space(tg_sim_t *sim, const tg_player_t *p, const tg_item_t *item,
                                 int *can_take)
{
    const tg_item_def_t *def = tg_item_def(sim, item->type);
    int32_t i;
    int32_t num = 50;
    int take = 0;

    *can_take = 0;
    if (def && def->is_pickup) {
        *can_take = 1;
        return TG_OK;
    }
    if (item->unique_stack)
        return TG_UNPORTED(sim, 32302);
    if (tg_c_is_coin(item->type))
        num = 54;
    for (i = 0; i < num; i++) {
        if (tg_c_can_slot_accept(&p->inventory[i], item)) {
            take = 1;
            break;
        }
    }
    if (!take && item->ammo > 0 && !item->not_ammo) {
        for (i = 54; i < 58; i++) {
            /* CanGoIntoAmmoOnPickup Player.cs 32368. */
            if (!tg_c_can_fill_empty_ammo_slot(item) && p->inventory[i].type == 0)
                continue;
            if (tg_c_can_slot_accept(&p->inventory[i], item)) {
                take = 1;
                break;
            }
        }
    }
    if (!take) {
        for (i = 54; i < 58; i++) {
            if (p->inventory[i].type > 0 && p->inventory[i].stack < p->inventory[i].max_stack
                && tg_c_item_same(item, &p->inventory[i])
                && p->inventory[i].prefix == item->prefix) {
                take = 1;
                break;
            }
        }
    }
    if (!take && (p->void_vault_info.value & 1u))
        return TG_UNPORTED(sim, 32336);
    *can_take = take;
    return TG_OK;
}

/* Player.cs 28821 (item_pickup.c pull_item_pickup): magnet pull. */
TG_HD static void tg_c_pull_item_pickup(const tg_player_t *p, tg_item_t *it, float speed, int acc)
{
    float vx = it->position.x + (float)(it->width / 2);
    float vy = it->position.y + (float)(it->height / 2);
    float num = (p->position.x + (float)(p->width / 2)) - vx;
    float num2 = (p->position.y + (float)(p->height / 2)) - vy;
    float num3 = sqrtf(num * num + num2 * num2);
    num3 = speed / num3;
    num *= num3;
    num2 *= num3;
    it->velocity.x = (it->velocity.x * (float)(acc - 1) + num) / (float)acc;
    it->velocity.y = (it->velocity.y * (float)(acc - 1) + num2) / (float)acc;
}

/* tr_tick_player_grab_items, item_pickup.c 787 / Player.GrabItems
 * Player.cs 28725. */
TG_HD static int tg_grab_items(tg_sim_t *sim, int32_t slot)
{
    tg_player_t *p;
    int32_t j;
    int rc;

    if (slot != 0)
        return TG_UNPORTED(sim, 28725);
    p = &sim->players[slot];
    if (!p->active)
        return TG_OK;
    for (j = 0; j < sim->item_count; j++) {
        tg_item_t *item = &sim->items[j];
        int32_t grab_range;
        int can_take = 0;

        if (!item->active || item->shimmer_time != 0.0f || item->no_grab_delay != 0
            || item->player_index_the_item_is_reserved_for != slot)
            continue;
        /* CanAcceptItemIntoInventory: preventAllItemPickups admits only
         * IgnoresEncumberingStone items (not Gel). */
        if (p->prevent_all_item_pickups)
            continue;
        if (!tg_c_world_item_ported(sim, item->type))
            return TG_UNPORTED(sim, 28740);
        if (item->shimmered)
            return TG_UNPORTED(sim, 28745);
        /* GetItemGrabRange, player_helper.c 66. */
        grab_range = 42;
        if (p->gold_ring && tg_c_is_coin(item->type))
            grab_range += 350;
        if (p->mana_magnet && (item->type == 184 || item->type == 1735 || item->type == 1868))
            grab_range += 300;
        if (p->life_magnet && (item->type == 58 || item->type == 1734 || item->type == 1867))
            grab_range += 250;
        if (p->treasure_magnet)
            grab_range += 150;
        if (tg_c_rect_intersects((int32_t)p->position.x, (int32_t)p->position.y, p->width,
                                 p->height, (int32_t)item->position.x,
                                 (int32_t)item->position.y, item->width, item->height)) {
            if (slot == sim->world.my_player
                && (p->inventory[p->selected_item].type != 0 || p->item_animation <= 0)) {
                rc = tg_c_pickup_item(sim, p, item);
                if (rc != TG_OK)
                    return rc;
            }
            continue;
        }
        if (!tg_c_rect_intersects((int32_t)p->position.x - grab_range,
                                  (int32_t)p->position.y - grab_range,
                                  p->width + grab_range * 2, p->height + grab_range * 2,
                                  (int32_t)item->position.x, (int32_t)item->position.y,
                                  item->width, item->height))
            continue;
        rc = tg_c_item_space(sim, p, item, &can_take);
        if (rc != TG_OK)
            return rc;
        if (!can_take)
            continue;
        item->shimmered = 0;
        item->being_grabbed = 1;
        if (p->difficulty == 3)
            return TG_UNPORTED(sim, 28759);
        if (p->mana_magnet && (item->type == 184 || item->type == 1735 || item->type == 1868)) {
            tg_c_pull_item_pickup(p, item, 12.0f, 5);
            continue;
        }
        if (p->life_magnet && (item->type == 58 || item->type == 1734 || item->type == 1867)) {
            tg_c_pull_item_pickup(p, item, 15.0f, 5);
            continue;
        }
        if (p->gold_ring && tg_c_is_coin(item->type)) {
            tg_c_pull_item_pickup(p, item, 12.0f, 5);
            continue;
        }
        {
            float grab = sim->world.player_item_grab_speed;
            float grab_max = sim->world.player_item_grab_speed_max;
            const float x_pull = 0.75f;
            /* Player.cs 28787: double compares. */
            if ((double)p->position.x + (double)p->width * 0.5
                > (double)item->position.x + (double)item->width * 0.5) {
                if (item->velocity.x < grab_max + p->velocity.x)
                    item->velocity.x += grab;
                if (item->velocity.x < 0.0f)
                    item->velocity.x += grab * x_pull;
            } else {
                if (item->velocity.x > 0.0f - grab_max + p->velocity.x)
                    item->velocity.x -= grab;
                if (item->velocity.x > 0.0f)
                    item->velocity.x -= grab * x_pull;
            }
            if ((double)p->position.y + (double)p->height * 0.5
                > (double)item->position.y + (double)item->height * 0.5) {
                if (item->velocity.y < grab_max)
                    item->velocity.y += grab;
                if (item->velocity.y < 0.0f)
                    item->velocity.y += grab * x_pull;
            } else {
                if (item->velocity.y > 0.0f - grab_max)
                    item->velocity.y -= grab;
                if (item->velocity.y > 0.0f)
                    item->velocity.y -= grab * x_pull;
            }
        }
    }
    return TG_OK;
}

#endif
