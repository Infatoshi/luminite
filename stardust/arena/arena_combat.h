/* arena_combat.h: the player's item check (Copper Shortsword use spawns
 * projectile 938), Projectile.Damage on NPCs, NPC.StrikeNPC, death and
 * loot, item slots (dropped gel) and GrabItems, on the arena scenario's
 * paths. Owner: combat lane. Projectile.Update / Kill / NewProjectile are
 * lifted from hellstone (gen_device.py, arena_proj.h); tg_phase_projectile
 * and tg_projectile_new call them.
 *
 * Ported from the oracle-verified hellstone C (oracle lines in comments):
 *   src/player/item_check.c, item_shoot.c, item_consume.c, item_place.c
 *   src/npc/combat.c, loot.c, death_events.c, src/item/item_new.c,
 *   item_update.c, item_liquids.c, item_pickup.c.
 * Paths the arena does not take fail closed with TG_UNPORTED(sim, line).
 * Writes that only land in fields the slim sim does not keep are omitted
 * and named where they happen: Main.dust / gore dummy slots (presentation),
 * Player.lastVisualizedSelectedItem (read only by the client draw path;
 * dedServ returns before ApplyUseStyle reads it), Recipe.FindRecipes (UI
 * recipe list).
 */
#ifndef TG_ARENA_COMBAT_H
#define TG_ARENA_COMBAT_H

#include "arena_dev.h"
#include "arena_combat_cq.h"

enum {
    TG_ITEM_GEL = 23,
    TG_ITEM_COPPER_SHORTSWORD = 3507,
    TG_ITEM_PLATINUM_SHORTSWORD = 3483, /* arena-ks */
    TG_PROJ_COPPER_STAB = 938,
    TG_INVENTORY = 59
};

/* ------------------------------------------------------------------ */
/* Shared helpers                                                       */
/* ------------------------------------------------------------------ */

/* System.Math.Round MidpointRounding.ToEven (item_check.c 43). */
TG_HD static TG_FN int32_t tg_c_math_round(double x)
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
TG_HD static TG_FN void tg_item_construct_new(tg_item_t *it)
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
TG_HD static TG_FN void tg_item_set_defaults_zero(const tg_sim_t *sim, tg_item_t *it)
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
TG_HD static TG_FN int tg_item_apply_defaults(const tg_sim_t *sim, tg_item_t *it, int32_t type)
{
    const tg_item_def_t *d = tg_item_def(sim, type);
    if (!d)
        return 0;
    *it = d->it;
    return 1;
}

/* Item.CanCombineStackInWorld, item_pickup.c 31. */
TG_HD static TG_FN int tg_item_can_combine_stack_in_world(const tg_item_t *it)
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

namespace tgl_prefix {
TG_HD TG_LIFT_PUB int tr_item_prefix(tg_sim_t *sim, tg_item_t *it, int32_t prefix_we_want);
}

/* Item.NewItem_Inner, item_new.c 263 / Item.cs 50476-50572, for the
 * def-table types. Item.Prefix (prefix.c 703) returns before any draw for
 * pfix 0, for items that cannot take prefixes, and for pfix -1 with
 * maxStack > 1; the def row records whether a -1 roll could draw, and
 * that case fails closed. */
TG_HD static TG_FN int tg_item_new_item(tg_sim_t *sim, int32_t x, int32_t y, int32_t width,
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
    /* Item.Prefix Item.cs 50542 (prefix.c, lifted): returns before any
     * draw for pfix 0, items that cannot take prefixes, and pfix -1 with
     * maxStack > 1 (the def row's prefix_draws is 0). */
    if (pfix != 0 && def->prefix_draws) {
        int prc = tgl_prefix::tr_item_prefix(sim, it, pfix);
        if (prc != TG_OK)
            return prc;
    }
    it->stack = stack;
    it->position.x = (float)(x + width / 2 - it->width / 2);
    it->position.y = (float)(y + height / 2 - it->height / 2);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->tiles.world;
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
/* The lifted Projectile.Update / Kill / NewProjectile (gen_device.py,
 * arena_player_gen.inc; arena_proj.h is the slim side). */
namespace tgl_projectile_update {
TG_HD TG_LIFT_PUB int tr_tick_phase_projectile(tg_sim_t *sim, int32_t slot);
}
namespace tgl_projectile_new {
TG_HD TG_LIFT_PUB int tr_projectile_new(tg_sim_t *sim, float x, float y, float vx, float vy, int32_t type,
                                   int32_t damage, float knock_back, int32_t owner, float ai0,
                                   float ai1, float ai2, int32_t *out_slot);
}

/* Projectile.NewProjectile (projectile_new.c tr_projectile_new, lifted). */
TG_HD static TG_FN int tg_projectile_new(tg_sim_t *sim, float x, float y, float vx, float vy,
                                   int32_t type, int32_t damage, float knock_back,
                                   int32_t owner, float ai0, float ai1, float ai2,
                                   int32_t *out_slot)
{
    return tgl_projectile_new::tr_projectile_new(sim, x, y, vx, vy, type, damage, knock_back, owner, ai0,
                                                 ai1, ai2, out_slot);
}

/* ------------------------------------------------------------------ */
/* NPC strike, hit effect, death and loot                               */
/* ------------------------------------------------------------------ */

/* Main.DamageVar with luck, combat.c 279 / Main.cs 57325. */
TG_HD static TG_FN int32_t tg_c_damage_var(tg_sim_t *sim, float dmg, int32_t percent, float luck)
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
TG_HD static TG_FN int32_t tg_c_roll_luck(tg_sim_t *sim, const tg_player_t *pl, int32_t range,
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
    return type == 1 || type == 61 || type == 69 || type == 224 || type == 225
        || type == 50 /* King Slime (arena-ks) */
        || type == 4 || type == 5 /* Eye of Cthulhu, Servant (arena-eoc) */
        || type == 2 || (type >= 190 && type <= 194) /* demon eyes (night spawns) */
        || type == 3 || type == 132 || (type >= 186 && type <= 189) || type == 200
        || type == 590 || type == 53 || type == 536 /* zombies, Groom, Bride (night spawns) */
        || type == 223 /* Raincoat Zombie (night rain) */
        || (type >= 13 && type <= 15); /* Eater of Worlds head / body / tail (step 4) */
}

/* Gore.NewGore Gore.cs 1092-1260 (combat.c gore_new_slot) for the arena's
 * gore types: the slot is the next free one, the two velocity draws
 * happen while one is free, and a gore spawned outside the world is
 * deactivated at once; the gore phase resets it (tg_phase_gore). The slim keeps the live count (parity.c checks it
 * against Main.gore). */
TG_HD static TG_FN int tg_gore_new(tg_sim_t *sim, float x, float y, int32_t type)
{
    int32_t tx;
    int32_t ty;
    if (sim->world.net_mode == 2 || sim->world.game_paused || sim->world.world_gen_gen)
        return TG_OK;
    if (type <= 0)
        return TG_OK;
    /* Vulture 86-88, flying fish 312-313, umbrella slime 314, King Slime 734: none has a
     * NewGore type arm (Gore.cs 1153) or SpecialAI 3. */
    if (!(type >= 86 && type <= 88) && !(type >= 97 && type <= 98) && !(type >= 312 && type <= 314)
        && type != 734 /* King Slime: death and teleport */
        && !(type >= 1 && type <= 10) /* Eye of Cthulhu, Servant, demon eye, zombie gores */
        && type != 154 && !(type >= 241 && type <= 253) && !(type >= 262 && type <= 264)
        && !(type >= 309 && type <= 311) /* Raincoat Zombie */
        && !(type >= 24 && type <= 29) /* Eater of Worlds segments */
        /* demon eye and zombie variants (combat.c k_hfx 190-194, 132, 186-189, 200) */)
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

/* The gore phase (Main.DoUpdateInWorld gore loop, combat.c
 * tr_npc_gore_update, after the NPCs): with Main.ignoreErrors on (the
 * env's setting) a sticky gore's Gore.Update throws at its texture read
 * (Gore.cs 799) and the slot becomes new Gore(), drawing nothing. Every
 * arena gore type is sticky while goreTime is nonzero (combat.c
 * gore_new_slot), so every live gore dies here; other cases fail closed. */
TG_HD static TG_FN int tg_phase_gore(tg_sim_t *sim)
{
    if (sim->gore_count == 0 || sim->world.net_mode == 2)
        return TG_OK;
    if (!sim->world.ignore_errors || sim->world.gore_gore_time == 0)
        return TG_UNPORTED(sim, 15354);
    sim->gore_count = 0;
    return TG_OK;
}

/* VanillaHitEffect (combat.c hit_effect) for the combat types, with the
 * dust on the slim pool (arena_dust.h), culled off screen before any draw:
 * the green slime's splatter (type 1, NPC.cs 68741), the umbrella slime's
 * (hfx row 225, NPC.cs 68977) and the vulture's blood and gores (hfx row
 * 61, NPC.cs 70277). Color, alpha and the gore scale are presentation. */
TG_HD static TG_FN int tg_c_hit_effect(tg_sim_t *sim, tg_npc_t *npc, int32_t hit_direction, double dmg)
{
    int32_t i;
    int32_t dust;
    int32_t alpha;
    int rc;

    if (!npc->active)
        return TG_OK;
    if (npc->daybreak && npc->life <= 0)
        return TG_UNPORTED(sim, 66142);
    if (npc->type == 4) {
        /* VanillaHitEffect type 4, combat.c hit_effect_eoc / NPC.cs
         * 70863-70883: blood (dust 5); on death 150 more and the gores 2, 7,
         * 9, 10 twice, each velocity rolled before its NewGore. */
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                                 (float)hit_direction, -1.0f, 0, 1.0f, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            return TG_OK;
        }
        for (i = 0; i < 150; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                             (float)(2 * hit_direction), -2.0f, 0, 1.0f, NULL);
            if (rc != TG_OK)
                return rc;
        }
        for (i = 0; i < 2; i++) {
            static const int32_t k_g[4] = {2, 7, 9, 10};
            static const uint32_t k_site[4] = {70877u, 70878u, 70879u, 70881u};
            int32_t q;
            for (q = 0; q < 4; q++) {
                (void)tr_rng_next_range(&sim->main_rand, -30, 31, k_site[q]);
                (void)tr_rng_next_range(&sim->main_rand, -30, 31, k_site[q]);
                rc = tg_gore_new(sim, npc->position.x, npc->position.y, k_g[q]);
                if (rc != TG_OK)
                    return rc;
            }
        }
        return TG_OK;
    }
    if (npc->type == 5) {
        /* VanillaHitEffect type 5, combat.c k_hfx row 5 (NPC.cs 70931):
         * dust 5 (50 per lifeMax alive, 20 on death), gores 6 and 7. */
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 50.0; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                                 (float)hit_direction, -1.0f, 0, 1.0f, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            return TG_OK;
        }
        for (i = 0; i < 20; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                             (float)(2 * hit_direction), -2.0f, 0, 1.0f, NULL);
            if (rc != TG_OK)
                return rc;
        }
        rc = tg_gore_new(sim, npc->position.x, npc->position.y, 6);
        if (rc == TG_OK)
            rc = tg_gore_new(sim, npc->position.x, npc->position.y, 7);
        return rc;
    }
    if (npc->type >= 13 && npc->type <= 15) {
        /* VanillaHitEffect type 13/14/15 (combat.c / NPC.cs 71193-71217):
         * dust 18 (100 per lifeMax alive, 50 on death at (hd, -2)), then the
         * segment's two gores (24/25, 26/27, 28/29). */
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 18,
                                 (float)hit_direction, -1.0f, npc->alpha, npc->scale, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            return TG_OK;
        }
        for (i = 0; i < 50; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 18,
                             (float)hit_direction, -2.0f, npc->alpha, npc->scale, NULL);
            if (rc != TG_OK)
                return rc;
        }
        {
            int32_t g0 = npc->type == 13 ? 24 : (npc->type == 14 ? 26 : 28);
            rc = tg_gore_new(sim, npc->position.x, npc->position.y, g0);
            if (rc == TG_OK)
                rc = tg_gore_new(sim, npc->position.x, npc->position.y, g0 + 1);
            return rc;
        }
    }
    if (npc->type == 50) {
        /* VanillaHitEffect type 50, combat.c hit_effect_king_slime / NPC.cs
         * 69476-69505: dust 4 (alpha 175), on death 200 more, gore 734 and
         * 4-7 blue slimes from the next slots. */
        if (npc->life > 0) {
            for (i = 0; (double)i < dmg / (double)npc->life_max * 300.0; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 4,
                                 (float)hit_direction, -1.0f, 175, 1.0f, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            return TG_OK;
        }
        for (i = 0; i < 200; i++) {
            rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 4,
                             (float)(2 * hit_direction), -2.0f, 175, 1.0f, NULL);
            if (rc != TG_OK)
                return rc;
        }
        rc = tg_gore_new(sim, npc->position.x + (float)(npc->width / 2) - 40.0f, npc->position.y, 734);
        if (rc != TG_OK)
            return rc;
        if (sim->world.net_mode == 1)
            return TG_OK;
        {
            int32_t n = tr_rng_next_max(&sim->main_rand, 4, 69493u) + 4;
            for (i = 0; i < n; i++) {
                int32_t x = tr_f32_to_i32(npc->position.x)
                    + tr_rng_next_max(&sim->main_rand, npc->width - 32, 69495u);
                int32_t y = tr_f32_to_i32(npc->position.y)
                    + tr_rng_next_max(&sim->main_rand, npc->height - 32, 69496u);
                int32_t slot = -1;
                tg_npc_t *m;
                rc = tg_npc_new(sim, x, y, 1, npc->who_am_i + 1, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TG_OK)
                    return rc;
                m = &sim->npcs[slot];
                rc = tg_npc_set_defaults_keep_place(sim, m, 1);
                if (rc != TG_OK)
                    return rc;
                m->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -15, 16, 69499u) * 0.1f;
                m->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -30, 1, 69500u) * 0.1f;
                m->ai[0] = (float)(-1000 * tr_rng_next_max(&sim->main_rand, 3, 69501u));
                m->ai[1] = 0.0f;
            }
        }
        return TG_OK;
    }
    {
        /* Demon eyes and zombies: combat.c hit_effect type 2 (NPC.cs
         * 70140-70184) and the k_hfx rows 190-194 / 3, 132, 186-189, 200,
         * 590, 53, 536, 223 (NPC.cs 70562-70745, hit_effect_table): dust 5 (100 per
         * lifeMax alive, 50 on death), then the row's gores. */
        static const int16_t k_rows[17][7] = {
            /* type, gores (0 ends) */
            {2, 1, 2, 0, 0, 0, 0},
            {190, 249, 2, 0, 0, 0, 0},
            {191, 248, 2, 0, 0, 0, 0},
            {192, 247, 2, 0, 0, 0, 0},
            {193, 252, 253, 0, 0, 0, 0},
            {194, 250, 251, 0, 0, 0, 0},
            {3, 3, 4, 4, 5, 5, 0},
            {590, 3, 4, 4, 5, 5, 0},
            {132, 154, 4, 4, 5, 5, 0},
            {186, 241, 4, 4, 5, 5, 242},
            {187, 4, 4, 5, 5, 0, 0},
            {189, 246, 4, 4, 5, 5, 0},
            {188, 243, 244, 244, 245, 245, 0},
            {200, 262, 263, 263, 264, 264, 0},
            {53, 3, 4, 4, 5, 5, 0},
            {536, 3, 4, 4, 5, 5, 0},
            {223, 309, 310, 310, 311, 311, 0},
        };
        /* Gore offsets: the eyes' second gore at x + 14; the zombie body
         * gores (ZOMBIE_BODY / BONES) at y + 20, 20, 34, 34. */
        int32_t r;
        for (r = 0; r < 17; r++)
            if (k_rows[r][0] == npc->type)
                break;
        if (r < 17) {
            int eye = r < 6;
            int32_t t = npc->type;
            if (npc->life > 0) {
                for (i = 0; (double)i < dmg / (double)npc->life_max * 100.0; i++) {
                    rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                                     (float)hit_direction, -1.0f, 0, 1.0f, NULL);
                    if (rc != TG_OK)
                        return rc;
                }
                if (t == 186 && tr_rng_next_max(&sim->main_rand, 5, 70568u) == 0) {
                    rc = tg_gore_new(sim, npc->position.x, npc->position.y, 242);
                    if (rc != TG_OK)
                        return rc;
                }
                if (t == 187) {
                    /* hfx_zombie_blue_dust: Dust.NewDust(position, width, 24, 4). */
                    for (i = 0; (double)i < dmg / (double)npc->life_max * 200.0; i++) {
                        rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, 24, 4,
                                         (float)hit_direction, -1.0f, 125, 1.0f, NULL);
                        if (rc != TG_OK)
                            return rc;
                    }
                }
                if (t == 590 && !npc->wet) {
                    for (i = 0; i < 3; i++) {
                        rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, 24, 6,
                                         (float)hit_direction, -1.0f, 125, 1.0f, NULL);
                        if (rc != TG_OK)
                            return rc;
                    }
                }
                return TG_OK;
            }
            for (i = 0; i < 50; i++) {
                rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height, 5,
                                 eye ? (float)(2 * hit_direction) : 2.5f * (float)hit_direction,
                                 eye ? -2.0f : -2.5f, 0, 1.0f, NULL);
                if (rc != TG_OK)
                    return rc;
            }
            if (t == 187) {
                for (i = 0; i < 25; i++) {
                    rc = tg_dust_new(sim, npc->position.x, npc->position.y, npc->width, 24, 4,
                                     (float)hit_direction, -1.0f, 125, 1.0f, NULL);
                    if (rc != TG_OK)
                        return rc;
                }
            }
            {
                int32_t q;
                int32_t body = 0;
                for (q = 1; q < 7 && k_rows[r][q] != 0; q++) {
                    int32_t g = k_rows[r][q];
                    float dx = 0.0f;
                    float dy = 0.0f;
                    if (eye) {
                        dx = q == 2 ? 14.0f : 0.0f;
                    } else if (g == 4 || g == 5 || g == 244 || g == 245 || g == 263 || g == 264
                               || g == 310 || g == 311) {
                        dy = body < 2 ? 20.0f : 34.0f;
                        body++;
                    }
                    rc = tg_gore_new(sim, npc->position.x + dx, npc->position.y + dy, g);
                    if (rc != TG_OK)
                        return rc;
                }
            }
            if (t == 186 && tr_rng_next_max(&sim->main_rand, 2, 70744u) == 0)
                return tg_gore_new(sim, npc->position.x, npc->position.y, 242);
            return TG_OK;
        }
    }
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
TG_HD static TG_FN int tg_c_drop_money(tg_sim_t *sim, tg_npc_t *npc, const tg_player_t *pl);

/* loot.c drop_item_box: Item.NewItem plus CommonCode.ModifyItemDropFromNPC
 * (gel takes the slime's color, CommonCode.cs 112). */
TG_HD static TG_FN int tg_c_drop_item_box(tg_sim_t *sim, tg_npc_t *npc, int32_t x, int32_t y, int32_t w,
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
TG_HD static TG_FN int tg_c_drop_item_from_npc(tg_sim_t *sim, tg_npc_t *npc, int32_t type, int32_t stack)
{
    int32_t x = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.x) + (float)npc->width / 2.0f);
    int32_t y = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.y) + (float)npc->height / 2.0f);
    return tg_c_drop_item_box(sim, npc, x, y, 0, 0, type, stack, -1);
}

/* Item.NewItem((int)position.X, (int)position.Y, width, height, type,
 * stack), pfix 0: loot.c drop_item_npc_rect (money, hearts, stars). */
TG_HD static TG_FN int tg_c_drop_item_npc_rect(tg_sim_t *sim, tg_npc_t *npc, int32_t type, int32_t stack)
{
    return tg_c_drop_item_box(sim, npc, tr_f32_to_i32(npc->position.x),
                              tr_f32_to_i32(npc->position.y), npc->width, npc->height, type,
                              stack, 0);
}

/* NPCLoot_DropMoney, loot.c drop_money / NPC.cs 60712-60814. */
TG_HD static TG_FN int tg_c_drop_money(tg_sim_t *sim, tg_npc_t *npc, const tg_player_t *pl)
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
TG_HD static TG_FN int32_t tg_c_find_closest(const tg_sim_t *sim, float px, float py, int32_t width,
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
TG_HD static TG_FN int tg_c_npc_loot(tg_sim_t *sim, tg_npc_t *npc)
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
            rc = tg_c_drop_item_from_npc(sim, npc, 1309, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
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
    } else if (npc->type == 4) {
        /* Eye of Cthulhu rows 114-129 (ItemDropDatabase.cs RegisterBoss_EOC),
         * normal mode: the bag and the master drops draw nothing; the
         * crimson rules need WorldGen.crimson. */
        if (tg_c_expert_mode(sim) || sim->world.override_for_master_mode)
            return TG_UNPORTED(sim, 114);
        if (npc->boss) { /* trophy 1360 1/10, LegacyHack_IsABoss */
            roll = tg_c_roll_luck(sim, pl, 10, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 1360, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        {
            /* NotExpert 2112 1/7, 1299 1/40; then the evil's ore, arrows /
             * seeds: crimson 880 30-90, 2171 1-3; corruption 47 20-50,
             * 56 30-90, 59 1-3. */
            static const int32_t k_item[7] = {2112, 1299, 880, 2171, 47, 56, 59};
            static const int32_t k_den[7] = {7, 40, 1, 1, 1, 1, 1};
            static const int32_t k_lo[7] = {1, 1, 30, 1, 20, 30, 1};
            static const int32_t k_hi[7] = {1, 1, 90, 3, 50, 90, 3};
            int32_t q;
            for (q = 0; q < 7; q++) {
                if (q >= 2 && q < 4 && !sim->world.world_gen_crimson)
                    continue;
                if (q >= 4 && sim->world.world_gen_crimson)
                    continue;
                roll = tg_c_roll_luck(sim, pl, k_den[q], 35u);
                if (roll < 1) {
                    rc = tg_c_drop_item_from_npc(sim, npc, k_item[q],
                                                 tr_rng_next_range(&sim->main_rand, k_lo[q], k_hi[q] + 1, 36u));
                    if (rc != TG_OK)
                        return rc;
                }
            }
        }
    } else if (npc->type == 5) {
        /* Servant of Cthulhu: the global rules only. */
    } else if (npc->type >= 13 && npc->type <= 15) {
        /* Eater of Worlds segments, rows 13-15 after the globals, normal
         * mode: trophy 1361 1/10 if boss (LegacyHack_IsABoss); Shadow Scale
         * 86 1-2 1/2 and Demonite Ore 56 2-5 1/2 (DropBasedOnMasterAndExpert
         * Mode, default rules); the expert bag and master rules draw
         * nothing; then, boss only (LegacyHack_IsBossAndNotExpert), Demonite
         * Ore 56 20-60, Eater's Bone 994 1/20, Eater of Worlds Mask 2111 1/7.
         * DropEoWLoot (tg_c_check_dead) sets boss on the last segment. */
        if (tg_c_expert_mode(sim) || sim->world.override_for_master_mode)
            return TG_UNPORTED(sim, 59748);
        if (npc->boss) {
            roll = tg_c_roll_luck(sim, pl, 10, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 1361, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        roll = tg_c_roll_luck(sim, pl, 2, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 86, tr_rng_next_range(&sim->main_rand, 1, 3, 36u));
            if (rc != TG_OK)
                return rc;
        }
        roll = tg_c_roll_luck(sim, pl, 2, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 56, tr_rng_next_range(&sim->main_rand, 2, 6, 36u));
            if (rc != TG_OK)
                return rc;
        }
        if (npc->boss) {
            static const int32_t k_item[3] = {56, 994, 2111};
            static const int32_t k_den[3] = {1, 20, 7};
            static const int32_t k_lo[3] = {20, 1, 1};
            static const int32_t k_hi[3] = {60, 1, 1};
            int32_t q;
            for (q = 0; q < 3; q++) {
                roll = tg_c_roll_luck(sim, pl, k_den[q], 35u);
                if (roll < 1) {
                    rc = tg_c_drop_item_from_npc(sim, npc, k_item[q],
                                                 tr_rng_next_range(&sim->main_rand, k_lo[q], k_hi[q] + 1, 36u));
                    if (rc != TG_OK)
                        return rc;
                }
            }
        }
    } else if (npc->type == 2 || (npc->type >= 190 && npc->type <= 194)) {
        /* Demon eyes, rule 21 of rows 2 and 190-194: CommonDrop Black Lens
         * 236 1/100, chained TryIfFailedRandomRoll to CommonDrop Lens 38 1/3. */
        roll = tg_c_roll_luck(sim, pl, 100, 35u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 236, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        } else {
            roll = tg_c_roll_luck(sim, pl, 3, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 38, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
    } else if (npc->type == 53 || npc->type == 536) {
        /* The Groom (row 53: Top Hat 239, then 4271 1/5) and The Bride (row
         * 536: Wedding Veil 3478, Wedding Dress 3479, then 4271 1/5). */
        static const int32_t k_groom[2] = {239, 4271};
        static const int32_t k_bride[3] = {3478, 3479, 4271};
        const int32_t *items = npc->type == 53 ? k_groom : k_bride;
        int32_t cnt = npc->type == 53 ? 2 : 3;
        int32_t q;
        for (q = 0; q < cnt; q++) {
            roll = tg_c_roll_luck(sim, pl, items[q] == 4271 ? 5 : 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, items[q], tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
    } else if (npc->type == 3 || npc->type == 132 || (npc->type >= 186 && npc->type <= 189)
               || npc->type == 200 || npc->type == 590 || npc->type == 223) {
        /* Zombies, rows 3, 132, 186-189, 200, 590 after the globals: 186
         * Wooden Arrow 40 1-9 first; 187 Gel 1-2 and the Slime Staff
         * (DropBasedOnExpertMode 1/7000 expert, 1/10000 normal) first; then
         * Shackle 216 1/50, Zombie Arm 1304 1/250, 5332 1/1500; 590 Torch 8
         * 5-20 last. */
        static const int32_t k_item[3] = {216, 1304, 5332};
        static const int32_t k_den[3] = {50, 250, 1500};
        int32_t q;
        if (npc->type == 186) {
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 40, tr_rng_next_range(&sim->main_rand, 1, 10, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        if (npc->type == 187) {
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 23, tr_rng_next_range(&sim->main_rand, 1, 3, 36u));
                if (rc != TG_OK)
                    return rc;
            }
            roll = tg_c_roll_luck(sim, pl, tg_c_expert_mode(sim) ? 7000 : 10000, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 1309, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        for (q = 0; q < 3; q++) {
            roll = tg_c_roll_luck(sim, pl, k_den[q], 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, k_item[q], tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        if (npc->type == 223) {
            /* Row 223: OneFromOptions(20, 1135, 1136) (loot.c
             * try_one_from_options), then Glowstick 282 1-4. */
            roll = tg_c_roll_luck(sim, pl, 20, 26u);
            if (roll < 1) {
                int32_t pick = tr_rng_next_max(&sim->main_rand, 2, 27u);
                rc = tg_c_drop_item_from_npc(sim, npc, pick == 0 ? 1135 : 1136, 1);
                if (rc != TG_OK)
                    return rc;
            }
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 282, tr_rng_next_range(&sim->main_rand, 1, 5, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        if (npc->type == 590) {
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 8, tr_rng_next_range(&sim->main_rand, 5, 21, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
    } else if (npc->type == 50) {
        /* King Slime rows 1282-1296 (dump order; ItemDropDatabase.cs 389-402
         * and the trophy, 875). Normal mode only: the bag (expert), the
         * master-mode relic and pet are DropNothing / a false condition and
         * draw nothing. */
        if (tg_c_expert_mode(sim) || sim->world.override_for_master_mode)
            return TG_UNPORTED(sim, 389);
        /* Trophy 2489 1/10, LegacyHack_IsABoss (Conditions.cs 358). */
        if (npc->boss) {
            roll = tg_c_roll_luck(sim, pl, 10, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 2489, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        /* LeadingConditionRule NotExpert: every TryIfSucceeded child runs. */
        roll = tg_c_roll_luck(sim, pl, 4, 35u); /* Slimy Saddle 2430 1/4 */
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 2430, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        }
        roll = tg_c_roll_luck(sim, pl, 7, 35u); /* King Slime Mask 2493 1/7 */
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 2493, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        }
        /* OneFromOptions(1, 256, 257, 258) ninja armor (loot.c
         * try_one_from_options): RollLuck(1), then the pick. */
        roll = tg_c_roll_luck(sim, pl, 1, 26u);
        if (roll < 1) {
            static const int32_t k_ninja[3] = {256, 257, 258};
            int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 27u);
            rc = tg_c_drop_item_from_npc(sim, npc, k_ninja[pick], 1);
            if (rc != TG_OK)
                return rc;
        }
        /* NotScalingWithLuck Slime Hook 2585 1/3 (Next, not RollLuck),
         * OnFailedRoll Common Slime Gun 2610. */
        roll = tr_rng_next_max(&sim->main_rand, 3, 18u);
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 2585, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
            if (rc != TG_OK)
                return rc;
        } else {
            roll = tg_c_roll_luck(sim, pl, 1, 35u);
            if (roll < 1) {
                rc = tg_c_drop_item_from_npc(sim, npc, 2610, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
                if (rc != TG_OK)
                    return rc;
            }
        }
        roll = tg_c_roll_luck(sim, pl, 1, 35u); /* Solidifier 998 */
        if (roll < 1) {
            rc = tg_c_drop_item_from_npc(sim, npc, 998, tr_rng_next_range(&sim->main_rand, 1, 2, 36u));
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
    /* DoDeathEvents_SummonDungeonSpirit (death_events.c 668): needs
     * hardMode and Plantera down. */
    if (npc->life_max > 100 && npc->value > 0.0f && npc->type != 288 && npc->target >= 0
        && npc->target < 255 && sim->world.hard_mode && sim->world.npc_downed_plant_boss)
        return TG_UNPORTED(sim, 60307);
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 60418);
    if (npc->type == 50) {
        /* NPC.cs 60584-60596 (death_events.c case 50). The arena-ks setup
         * sets NPC.unlockedSlimeBlueSpawn, so the Nerdy Slime town NPC is
         * not spawned; SetEventFlagCleared(downedSlimeKing, 11). */
        if (sim->world.net_mode != 1 && !sim->world.npc_unlocked_slime_blue_spawn)
            return TG_UNPORTED(sim, 60590);
        if (!sim->world.npc_downed_slime_king) {
            sim->world.npc_downed_slime_king = 1;
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        }
    }
    if (npc->type >= 13 && npc->type <= 15 && npc->boss) {
        /* NPC.cs 60619-60628 (death_events.c case 13-15): the meteor flag,
         * then SetEventFlagCleared(downedBoss2, 14). */
        if (!sim->world.npc_downed_boss2 || tr_rng_next_max(&sim->main_rand, 2, 60624u) == 0)
            sim->world.world_gen_spawn_meteor = 1;
        if (!sim->world.npc_downed_boss2) {
            sim->world.npc_downed_boss2 = 1;
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        }
    }
    if (npc->type == 4) {
        /* NPC.cs 60616-60618: SetEventFlagCleared(downedBoss1, 13). */
        if (!sim->world.npc_downed_boss1) {
            sim->world.npc_downed_boss1 = 1;
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        }
    }
    if (npc->boss) {
        /* DoDeathEvents_DropBossPotionsAndHearts NPC.cs 60197-60243
         * (death_events.c 733): Lesser Healing Potions for King Slime and
         * the Eye of Cthulhu. */
        int32_t stack;
        int32_t n;
        int32_t k;
        if (npc->type != 50 && npc->type != 4 && !(npc->type >= 13 && npc->type <= 15))
            return TG_UNPORTED(sim, 60197);
        stack = tr_rng_next_range(&sim->main_rand, 5, 16, 60199u);
        rc = tg_c_drop_item_npc_rect(sim, npc, 28, stack);
        if (rc != TG_OK)
            return rc;
        n = tr_rng_next_max(&sim->main_rand, 5, 60229u) + 5;
        for (k = 0; k < n; k++) {
            rc = tg_c_drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TG_OK)
                return rc;
        }
        if (npc->type == 4)
            sim->world.npc_eo_c_killed_today = 1;
        if (sim->world.npc_eo_c_killed_today && sim->world.npc_wo_f_killed_today)
            return TG_UNPORTED(sim, 60190); /* the badger hat (5004) */
    }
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
    if (roll == 0 && npc->life_max > 1 && npc->damage > 0 && pl->stat_mana < pl->stat_mana_max2) {
        rc = tg_c_drop_item_npc_rect(sim, npc, 184, 1);
        if (rc != TG_OK)
            return rc;
    }
    /* NPCLoot_DropHeals type arms (loot.c drop_heals): the Eater of
     * Worlds' segments, NPC.cs 60397. */
    if (npc->type >= 13 && npc->type <= 15
        && tr_rng_next_max(&sim->main_rand, 4, 60397u) == 0 && pl->stat_life < pl->stat_life_max2)
        return tg_c_drop_item_npc_rect(sim, npc, 58, 1);
    return TG_OK;
}

/* NPC.checkDead, loot.c 2128 / NPC.cs 59362. */
TG_HD static TG_FN int tg_c_check_dead(tg_sim_t *sim, tg_npc_t *npc)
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
    if (npc->type >= 13 && npc->type <= 15) {
        /* NPC.DropEoWLoot NPC.cs 59748-59764 (loot.c drop_eow_loot): the last
         * segment standing is the boss. */
        int32_t i;
        int last = 1;
        for (i = 0; i < sim->npc_count; i++) {
            if (i == npc->who_am_i)
                continue;
            if (sim->npcs[i].active && sim->npcs[i].type >= 13 && sim->npcs[i].type <= 15) {
                last = 0;
                break;
            }
        }
        if (last)
            npc->boss = 1;
    }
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
TG_HD static TG_FN int tg_c_player_interaction(tg_sim_t *sim, tg_npc_t *npc, int32_t player)
{
    if (npc->real_life >= 0)
        return TG_UNPORTED(sim, 61097);
    if (npc->last_interaction == player)
        return TG_OK;
    if (!tg_c_combat_npc(npc->type))
        return TG_UNPORTED(sim, 61029);
    if (npc->type >= 13 && npc->type <= 15) {
        /* NPC.cs 61033-61039 (combat.c player_interaction): ApplyInteraction
         * on every other Eater of Worlds segment, in slot order. */
        int32_t i;
        for (i = 0; i < 200 && i < sim->npc_count; i++) {
            tg_npc_t *other = &sim->npcs[i];
            if (i == npc->who_am_i || !other->active)
                continue;
            if (other->type >= 13 && other->type <= 15) {
                if (other->real_life >= 0)
                    return TG_UNPORTED(sim, 61097);
                other->player_interaction[player] = 1u;
                if (player < 255)
                    other->last_interaction = player;
            }
        }
    }
    npc->player_interaction[player] = 1u;
    if (player < 255)
        npc->last_interaction = player;
    return TG_OK;
}

/* NPC.StrikeNPC(HitInfo), combat.c 2316 / NPC.cs 65709. */
TG_HD static TG_FN int tg_c_strike_npc(tg_sim_t *sim, tg_npc_t *npc, int32_t damage, int crit,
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
TG_HD static TG_FN int tg_c_can_hit_with_melee_weapon(const tg_sim_t *sim, const tg_projectile_t *proj,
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
TG_HD static TG_FN int tg_c_aabb_v_line_width(float ox, float oy, float ow, float oh, float lsx, float lsy,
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
TG_HD static TG_FN int tg_c_colliding_rapier(const tg_projectile_t *proj, const tg_npc_t *npc)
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
TG_HD static TG_FN int tg_c_apply_hit(tg_sim_t *sim, tg_projectile_t *proj, tg_npc_t *npc, int32_t i,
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
TG_HD static TG_FN int tg_c_projectile_damage_npcs(tg_sim_t *sim, tg_projectile_t *proj)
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

TG_HD static inline void tg_c_swap_i32(int32_t *a, int32_t *b)
{
    int32_t t = *a;
    *a = *b;
    *b = t;
}

TG_HD static inline int32_t tg_c_to_tile_coord_d(double v)
{
    return tr_f64_to_i32(v) >> 4;
}

/* tr_tick_phase_run(sim, "projectile", slot): tr_tick_phase_projectile /
 * update_one, projectile_update.c 6101-6273 (Projectile.Update
 * Projectile.cs 12986-13500). */
/* Projectile.Update (projectile_update.c tr_tick_phase_projectile, lifted). */
TG_HD static TG_FN int tg_phase_projectile(tg_sim_t *sim, int32_t slot)
{
    return tgl_projectile_update::tr_tick_phase_projectile(sim, slot);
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
TG_HD static inline int tg_c_arena_sword(int32_t type)
{
    /* Copper (3507, stab 938) and Platinum (3483, stab 945) shortswords:
     * both SetDefaults1(6) (Item.cs 34084, 34317), so the same use style,
     * damage class and sets; only damage, times, knockback, scale, value
     * and the stab projectile differ. */
    return type == TG_ITEM_COPPER_SHORTSWORD || type == TG_ITEM_PLATINUM_SHORTSWORD;
}

TG_HD static inline int tg_c_item_check_ported(int32_t type)
{
    return type == 0 || tg_c_arena_sword(type);
}

/* item_update.c item_visual_effects (lifted, arena_player_gen.inc). */
namespace tgl_item_update {
TG_HD TG_LIFT_PUB int item_visual_effects(tg_sim_t *sim, tg_item_t *it);
}

/* attack_speed.c (lifted into arena_player_gen.inc, included after this
 * file): CombinedHooks use time and animation with the player's attack
 * speed. */
namespace tgl_attack_speed {
TG_HD TG_LIFT_PUB float tr_player_total_use_speed_multiplier(tg_sim_t *sim, const tg_player_t *p,
                                                        const tg_item_t *it);
TG_HD TG_LIFT_PUB int32_t tr_player_total_use_time(tg_sim_t *sim, const tg_player_t *p, float use_time,
                                              const tg_item_t *it);
TG_HD TG_LIFT_PUB int32_t tr_player_total_animation_time(tg_sim_t *sim, const tg_player_t *p,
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
TG_HD static TG_FN int tg_c_item_check_shoot(tg_sim_t *sim, tg_player_t *p, tg_item_t *sitem,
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

    if (!tg_c_arena_sword(sitem->type))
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
TG_HD static TG_FN int tg_c_owner_only_code(tg_sim_t *sim, tg_player_t *p, tg_item_t *it,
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
TG_HD TG_LIFT_PUB int tr_item_get_draw_hitbox(tg_sim_t *sim, int32_t type, int32_t *w, int32_t *h);
TG_HD TG_LIFT_PUB int tr_player_apply_use_style(tg_sim_t *sim, tg_player_t *p, const tg_item_t *it,
                                           int32_t fw, int32_t fh, float mount_offset);
TG_HD TG_LIFT_PUB int tr_player_apply_hold_style(tg_sim_t *sim, tg_player_t *p, const tg_item_t *it,
                                            int32_t fw, int32_t fh, float mount_offset);
}
using tgl_use_style::tr_item_get_draw_hitbox;
using tgl_use_style::tr_player_apply_use_style;
using tgl_use_style::tr_player_apply_hold_style;

/* tr_tick_player_item_check / item_check_inner, item_check.c 2420-2937
 * (Player.ItemCheck Player.cs 35545). */
TG_HD static TG_FN int tg_item_check(tg_sim_t *sim, int32_t slot)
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
        if (p->auto_reuse_glove && tg_c_arena_sword(item->type))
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
TG_HD static TG_FN int tg_phase_before_items(tg_sim_t *sim)
{
    sim->world.item_number_of_new_items = 0;
    return TG_OK;
}

/* Item.CombineWithNearbyItems, item_update.c 209 / Item.cs 49973. */
TG_HD static TG_FN void tg_c_combine_with_nearby(tg_sim_t *sim, int32_t my)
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
    ctx->world = (tr_world_t *)&sim->tiles.world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* Liquid splash, item_liquids.c 131: dummy dust writes only; the shimmer
 * splash draws Next(6) ten times. */
TG_HD static TG_FN void tg_c_item_splash(tg_sim_t *sim, const tg_item_t *it, int lava_flag, int leaving)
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
TG_HD static TG_FN int tg_c_item_move_in_world(tg_sim_t *sim, float gravity, float max_fall,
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
        const tr_world_t *w = &sim->tiles.world;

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
                    uint32_t bits = tg_rd_state(w, id).bits;
                    uint16_t type = tg_rd_tile_type(w, id);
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
TG_HD static TG_FN int tg_phase_item(tg_sim_t *sim, int32_t slot)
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
    /* Item.UpdateItem_VisualEffects (item_update.c item_visual_effects,
     * lifted): the light-flicker draws and the item's world light. */
    {
        int rc = tgl_item_update::item_visual_effects(sim, it);
        if (rc != TG_OK)
            return rc;
    }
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
TG_HD static TG_FN int tg_c_try_stack(tg_item_t *dest, tg_item_t *src)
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
/* item_new.c tr_item_set_defaults_in_place: Item.SetDefaults on an
 * existing Item keeps the Entity motion fields and the world-item timers
 * (and, for type 0, the size). Returns 0 when the type has no row. */
TG_HD static TG_FN int tg_item_set_defaults_in_place(tg_sim_t *sim, tg_item_t *it, int32_t id)
{
    tg_item_t keep = *it;
    if (id == 0) {
        memset(it, 0, sizeof(*it));
        tg_item_set_defaults_zero(sim, it);
    } else if (!tg_item_apply_defaults(sim, it, id)) {
        return 0;
    }
    it->direction = keep.direction;
    it->honey_wet = keep.honey_wet;
    it->position = keep.position;
    it->shimmer_wet = keep.shimmer_wet;
    it->velocity = keep.velocity;
    it->who_am_i = keep.who_am_i;
    it->being_grabbed = keep.being_grabbed;
    it->keep_time = keep.keep_time;
    it->new_and_shiny = keep.new_and_shiny;
    it->no_grab_delay = keep.no_grab_delay;
    it->own_ignore = keep.own_ignore;
    it->own_time = keep.own_time;
    it->shimmer_time = keep.shimmer_time;
    it->shimmered = keep.shimmered;
    it->time_left_in_which_the_item_cannot_be_taken_by_enemies
        = keep.time_left_in_which_the_item_cannot_be_taken_by_enemies;
    it->time_since_item_spawned = keep.time_since_item_spawned;
    if (id == 0) {
        it->width = keep.width;
        it->height = keep.height;
    }
    return 1;
}

TG_HD static TG_FN int tg_c_do_coins(tg_sim_t *sim, tg_player_t *p, int32_t i)
{
    int32_t j;
    for (;;) {
        if (p->inventory[i].stack != 100
            || (p->inventory[i].type != 71 && p->inventory[i].type != 72
                && p->inventory[i].type != 73))
            return TG_OK;
        if (!tg_item_set_defaults_in_place(sim, &p->inventory[i], p->inventory[i].type + 1))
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
        tg_item_set_defaults_in_place(sim, &p->inventory[i], 0);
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
TG_HD static TG_FN int tg_c_fits_ammo_slot(const tg_item_t *it)
{
    int paint = it->paint > 0 || it->paint_coating > 0;
    if ((it->type != 0 && it->ammo <= 0 && it->bait <= 0 && it->type != 530 && it->type != 849
         && !paint) || it->not_ammo)
        return it->type == 353;
    return 1;
}

TG_HD static TG_FN int tg_c_can_fill_empty_ammo_slot(const tg_item_t *it)
{
    int paint = it->paint > 0 || it->paint_coating > 0;
    if (it->bait <= 0 && !paint && it->type != 353 && it->type != 849 && it->type != 169
        && it->type != 75 && it->type != 23 && it->type != 408 && it->type != 370
        && it->type != 1246)
        return !it->not_ammo;
    return 0;
}

/* GetItem_FillEmptyInventorySlot, item_pickup.c 398. 1 when placed. */
TG_HD static TG_FN int tg_c_fill_empty(tg_sim_t *sim, tg_player_t *p, tg_item_t *it, int32_t i, int *rc)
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
TG_HD static TG_FN void tg_c_combat_text(tg_sim_t *sim, const tg_player_t *p)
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
TG_HD static TG_FN int tg_c_pickup_item(tg_sim_t *sim, tg_player_t *p, tg_item_t *it)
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
TG_HD static TG_FN int tg_c_item_space(tg_sim_t *sim, const tg_player_t *p, const tg_item_t *item,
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
TG_HD static TG_FN void tg_c_pull_item_pickup(const tg_player_t *p, tg_item_t *it, float speed, int acc)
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
TG_HD static TG_FN int tg_grab_items(tg_sim_t *sim, int32_t slot)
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
