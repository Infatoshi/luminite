/* NPC.NewNPC, GetAvailableNPCSlot, and SetDefaults via the generated table.
 * Oracle: NPC.cs 65240-65306 and SetDefaults 2649-11456. */

#include "terraria/npc/npc.h"
#include "terraria/tables/texture_sizes.h"

#include "terraria/collision_tile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const char *const k_guide_names[] = {
    "Joe", "Connor", "Tanner", "Wyatt", "Cody", "Levi", "Luke", "Jack",
    "Scott", "Logan", "Cole", "Asher", "Bradley", "Jacob", "Garrett", "Dylan",
    "Maxwell", "Steve", "Brett", "Andrew", "Harley", "Kyle", "Jake", "Ryan",
    "Jeffrey", "Seth", "Marty", "Brandon", "Zach", "Jeff", "Daniel", "Trent",
    "Kevin", "Brian", "Colin", "Jan"
};

/* MerchantNames. Localization/Content/en-US/Town.json. Insertion order. */
static const char *const k_merchant_names[] = {
    "Alfred", "Barney", "Calvin", "Edmund", "Edwin", "Eugene", "Frank",
    "Frederick", "Gilbert", "Gus", "Wilbur", "Seymour", "Louis", "Humphrey",
    "Harold", "Milton", "Mortimer", "Howard", "Walter", "Isaac", "Joseph",
    "Kristian", "Ralph"
};

/* SlimeNames_Blue. Localization/Content/en-US/Town.json. Insertion order. */
static const char *const k_slime_names_blue[] = {
    "Steve", "Seymour", "Simon", "Sheldon", "Sam", "Samson", "Sid", "Sigvard",
    "Stein", "Sean", "Samwise", "Snoot", "Swotty", "Stuart", "Stratford",
    "Saliva", "Sherman", "Stiltskin", "Shibboleet", "Sine", "Spock", "Smarty",
    "Sonic", "Sputnik", "Smoof", "Spetch", "Stevenson"
};

/* SkeletonMerchantNames. Localization/Content/en-US/Town.json. Insertion order. */
static const char *const k_skeleton_merchant_names[] = {
    "Skellington", "Bones McGee", "Gloomy Mays", "Jack Sellington", "Billy Marrows",
    "Tom", "Rattles Magoo", "Mandible Calavera", "Mika", "No-Eyed Wiley", "Victor"
};

/* Language "SlimeNames_Rainbow", en-US Town.json order (critters lane). */
static const char *const k_slime_names_rainbow[] = {
    "Sylvia", "Skye", "Stephanie", "Sophia", "Shanna", "Serenity", "Shian", "Slimestar",
    "Shimmer", "Surai", "Stella", "Sasha", "Sweety", "Sparkle", "Sapphire", "Seraph",
    "Starry", "Sprinkes", "Sherbet", "Sugar", "Stardew", "Sheena", "Sveta", "Shampoo",
    "Sproink", "Secreta", "Sponsa", "Skyler", "Sorai"
};

static const char *const k_travel_names[] = {
    "Abraham", "Bohemas", "Eladon", "Aphraim", "Gallius", "Llewellyn",
    "Riley", "Rawleigh", "Shipton", "Romeo", "Aedan", "Mercer", "Willy"
};

static int give_town_unique_data(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    const char *const *names;
    int32_t count;
    int32_t idx;
    const char *name;
    size_t nlen;

    /* GiveTownUniqueDataToNPCsThatNeedIt. NPC.cs 65308-65323. */
    if (!(npc->town_npc || (type >= 0 && tr_npc_sets_spawns_with_custom_name(type))
          || (type >= 0 && tr_npc_sets_acts_like_town_npc(type))))
        return TR_TICK_OK;
    if (type == 37) {
        /* Old Man: getNewNPCNameInner default "" (NPC.cs 1572), an empty
         * list draws nothing (NPC.cs 1474-1478); the OldMan profile's
         * GetNameForVariant repeats it. RollVariation is 0. */
        if (tr_tick_sim_intern(sim, "", 0, &npc->given_name) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "GiveTownUniqueData intern NPC.cs 65313");
        npc->town_npc_variation_index = 0;
        if (sim->world.npc_shimmered_town_npcs[type])
            npc->town_npc_variation_index = 1;
        npc->needs_unique_info_update = 1;
        return TR_TICK_OK;
    }
    if (type == 22) {
        names = k_guide_names;
        count = (int32_t)(sizeof(k_guide_names) / sizeof(k_guide_names[0]));
    } else if (type == 17) {
        /* Merchant (world lane; town NPC move-in fixture wl-movein). */
        names = k_merchant_names;
        count = (int32_t)(sizeof(k_merchant_names) / sizeof(k_merchant_names[0]));
    } else if (type == 368) {
        names = k_travel_names;
        count = (int32_t)(sizeof(k_travel_names) / sizeof(k_travel_names[0]));
    } else if (type == 453) {
        /* Skeleton Merchant (hv-p156-4269). */
        names = k_skeleton_merchant_names;
        count = (int32_t)(sizeof(k_skeleton_merchant_names) / sizeof(k_skeleton_merchant_names[0]));
    } else if (type == 670) {
        names = k_slime_names_blue;
        count = (int32_t)(sizeof(k_slime_names_blue) / sizeof(k_slime_names_blue[0]));
    } else if (type == 681) {
        names = k_slime_names_rainbow;
        count = (int32_t)(sizeof(k_slime_names_rainbow) / sizeof(k_slime_names_rainbow[0]));
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GiveTownUniqueData type=%d NPC.cs 65313",
                                (int)type);
    }
    /* getNewNPCName. NPC.cs 1466-1478. Then GetNameForVariant calls it again
     * (LegacyNPCProfile.cs 70). StackedNPCProfile.RollVariation is 0. */
    idx = tr_rng_next_max(&sim->gen_rand, count, 1477u);
    (void)idx;
    idx = tr_rng_next_max(&sim->gen_rand, count, 1477u);
    if (idx < 0 || idx >= count) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData name index NPC.cs 1477");
    }
    name = names[idx];
    nlen = strlen(name);
    if (nlen > 2147483647u)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData name length NPC.cs 1477");
    if (tr_tick_sim_intern(sim, name, (int32_t)nlen, &npc->given_name) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData intern NPC.cs 65313");
    npc->town_npc_variation_index = 0;
    if (type >= 0 && type < 688 && sim->world.npc_shimmered_town_npcs[type])
        npc->town_npc_variation_index = 1;
    npc->needs_unique_info_update = 1;
    return TR_TICK_OK;
}

static int32_t i32_sat(int64_t v)
{
    if (v > 2147483647LL)
        return 2147483647;
    if (v < (-2147483647LL - 1))
        return (int32_t)(-2147483647LL - 1);
    return (int32_t)v;
}

static uint8_t u8_from_i64(int64_t v)
{
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static int apply_set_defaults(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    uint32_t i;
    uint32_t n;
    tr_npc_color_t col;
    tr_npc_vec2_t vec;

    if (tr_npc_defaults_index(type) < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SetDefaults type=%d NPC.cs 2649",
                                (int)type);

    memset(npc, 0, sizeof(*npc));
    npc->active = tr_npc_defaults_active(type) ? 1u : 0u;
    npc->can_be_replaced_by_other_npcs = tr_npc_defaults_CanBeReplacedByOtherNPCs(type) ? 1u : 0u;
    npc->force_party_hat_on = tr_npc_defaults_ForcePartyHatOn(type) ? 1u : 0u;
    npc->gravity_ignores_liquid = tr_npc_defaults_GravityIgnoresLiquid(type) ? 1u : 0u;
    npc->gravity_ignores_space = tr_npc_defaults_GravityIgnoresSpace(type) ? 1u : 0u;
    npc->gravity_ignores_type = tr_npc_defaults_GravityIgnoresType(type) ? 1u : 0u;
    npc->is_a_bestiary_icon_dummy = tr_npc_defaults_IsABestiaryIconDummy(type) ? 1u : 0u;
    npc->spawned_from_statue = tr_npc_defaults_SpawnedFromStatue(type) ? 1u : 0u;
    npc->ai_action = i32_sat(tr_npc_defaults_aiAction(type));
    npc->ai_style = i32_sat(tr_npc_defaults_aiStyle(type));
    npc->alpha = i32_sat(tr_npc_defaults_alpha(type));
    npc->alt_texture = i32_sat(tr_npc_defaults_altTexture(type));
    npc->behind_tiles = tr_npc_defaults_behindTiles(type) ? 1u : 0u;
    npc->betsys_curse = tr_npc_defaults_betsysCurse(type) ? 1u : 0u;
    npc->blood_butchered = tr_npc_defaults_bloodButchered(type) ? 1u : 0u;
    npc->boss = tr_npc_defaults_boss(type) ? 1u : 0u;
    npc->breath = i32_sat(tr_npc_defaults_breath(type));
    npc->breath_counter = i32_sat(tr_npc_defaults_breathCounter(type));
    npc->can_display_buffs = tr_npc_defaults_canDisplayBuffs(type) ? 1u : 0u;
    npc->can_ghost_heal = tr_npc_defaults_canGhostHeal(type) ? 1u : 0u;
    npc->catch_item = i32_sat(tr_npc_defaults_catchItem(type));
    npc->catchable_npc_originally_friendly =
        tr_npc_defaults_catchableNPCOriginallyFriendly(type) ? 1u : 0u;
    npc->catchable_npc_temp_immunity_counter =
        i32_sat(tr_npc_defaults_catchableNPCTempImmunityCounter(type));
    npc->celled = tr_npc_defaults_celled(type) ? 1u : 0u;
    npc->chaseable = tr_npc_defaults_chaseable(type) ? 1u : 0u;
    npc->close_door = tr_npc_defaults_closeDoor(type) ? 1u : 0u;
    npc->cold_damage = tr_npc_defaults_coldDamage(type) ? 1u : 0u;
    npc->collide_x = tr_npc_defaults_collideX(type) ? 1u : 0u;
    npc->collide_y = tr_npc_defaults_collideY(type) ? 1u : 0u;
    col = tr_npc_defaults_color(type);
    npc->color.r = u8_from_i64(col.r);
    npc->color.g = u8_from_i64(col.g);
    npc->color.b = u8_from_i64(col.b);
    npc->color.a = u8_from_i64(col.a);
    npc->confused = tr_npc_defaults_confused(type) ? 1u : 0u;
    npc->damage = i32_sat(tr_npc_defaults_damage(type));
    npc->daybreak = tr_npc_defaults_daybreak(type) ? 1u : 0u;
    npc->def_damage = i32_sat(tr_npc_defaults_defDamage(type));
    npc->def_defense = i32_sat(tr_npc_defaults_defDefense(type));
    npc->defense = i32_sat(tr_npc_defaults_defense(type));
    npc->despawn_encouraged = tr_npc_defaults_despawnEncouraged(type) ? 1u : 0u;
    npc->direction = i32_sat(tr_npc_defaults_direction(type));
    npc->direction_y = i32_sat(tr_npc_defaults_directionY(type));
    npc->dont_count_me = tr_npc_defaults_dontCountMe(type) ? 1u : 0u;
    npc->dont_take_damage = tr_npc_defaults_dontTakeDamage(type) ? 1u : 0u;
    npc->dont_take_damage_from_hostiles =
        tr_npc_defaults_dontTakeDamageFromHostiles(type) ? 1u : 0u;
    npc->door_x = i32_sat(tr_npc_defaults_doorX(type));
    npc->door_y = i32_sat(tr_npc_defaults_doorY(type));
    npc->dripping = tr_npc_defaults_dripping(type) ? 1u : 0u;
    npc->dripping_slime = tr_npc_defaults_drippingSlime(type) ? 1u : 0u;
    npc->dripping_sparkle_slime = tr_npc_defaults_drippingSparkleSlime(type) ? 1u : 0u;
    npc->dryad_bane = tr_npc_defaults_dryadBane(type) ? 1u : 0u;
    npc->dryad_ward = tr_npc_defaults_dryadWard(type) ? 1u : 0u;
    npc->entity_id = tr_npc_defaults_entityId(type);
    npc->extra_value = i32_sat(tr_npc_defaults_extraValue(type));
    /* SetDefaults frame NPC.cs 11395-11401: default under dedServ, else the
     * first texture frame. */
    npc->frame.x = 0;
    npc->frame.y = 0;
    npc->frame.w = 0;
    npc->frame.h = 0;
    if (!sim->world.ded_serv) {
        int32_t tw;
        int32_t th;
        int32_t fh;
        int frc;

        /* A negative netID frames from its base type: SetDefaultsFromNetId
         * runs SetDefaults(NPCID.FromNetId(id)) (NPC.cs 1903-1907). The
         * defaults table's type column is that base type. */
        int32_t ftype = i32_sat(tr_npc_defaults_type(type));

        if (!tr_npc_texture_size(ftype, &tw, &th))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SetDefaults setFrameSize type %d NPC.cs 11401",
                                    (int)ftype);
        frc = tr_npc_frame_height(sim, ftype, &fh);
        if (frc != TR_TICK_OK)
            return frc;
        npc->frame.w = tw;
        npc->frame.h = fh;
    }
    npc->frame_counter = tr_npc_defaults_frameCounter(type);
    npc->friendly = tr_npc_defaults_friendly(type) ? 1u : 0u;
    npc->friendly_regen = i32_sat(tr_npc_defaults_friendlyRegen(type));
    npc->gfx_off_y = tr_npc_defaults_gfxOffY(type);
    npc->height = i32_sat(tr_npc_defaults_height(type));
    npc->hide = tr_npc_defaults_hide(type) ? 1u : 0u;
    npc->home_tile_x = i32_sat(tr_npc_defaults_homeTileX(type));
    npc->home_tile_y = i32_sat(tr_npc_defaults_homeTileY(type));
    npc->homeless = tr_npc_defaults_homeless(type) ? 1u : 0u;
    npc->honey_movement_speed = tr_npc_defaults_honeyMovementSpeed(type);
    npc->honey_wet = tr_npc_defaults_honeyWet(type) ? 1u : 0u;
    npc->housing_category = i32_sat(tr_npc_defaults_housingCategory(type));
    npc->ichor = tr_npc_defaults_ichor(type) ? 1u : 0u;
    npc->immortal = tr_npc_defaults_immortal(type) ? 1u : 0u;
    npc->javelined = tr_npc_defaults_javelined(type) ? 1u : 0u;
    npc->just_hit = tr_npc_defaults_justHit(type) ? 1u : 0u;
    npc->knock_back_resist = tr_npc_defaults_knockBackResist(type);
    npc->last_interaction = i32_sat(tr_npc_defaults_lastInteraction(type));
    npc->last_portal_color_index = i32_sat(tr_npc_defaults_lastPortalColorIndex(type));
    npc->lava_immune = tr_npc_defaults_lavaImmune(type) ? 1u : 0u;
    npc->lava_movement_speed = tr_npc_defaults_lavaMovementSpeed(type);
    npc->lava_wet = tr_npc_defaults_lavaWet(type) ? 1u : 0u;
    npc->life = i32_sat(tr_npc_defaults_life(type));
    npc->life_max = i32_sat(tr_npc_defaults_lifeMax(type));
    npc->life_regen = i32_sat(tr_npc_defaults_lifeRegen(type));
    npc->life_regen_count = i32_sat(tr_npc_defaults_lifeRegenCount(type));
    npc->life_regen_expected_loss_per_second =
        i32_sat(tr_npc_defaults_lifeRegenExpectedLossPerSecond(type));
    npc->love_struck = tr_npc_defaults_loveStruck(type) ? 1u : 0u;
    npc->marked_by_scythe_whip = tr_npc_defaults_markedByScytheWhip(type) ? 1u : 0u;
    npc->midas = tr_npc_defaults_midas(type) ? 1u : 0u;
    npc->name_over = tr_npc_defaults_nameOver(type);
    npc->needs_unique_info_update = tr_npc_defaults_needsUniqueInfoUpdate(type) ? 1u : 0u;
    npc->net_always = tr_npc_defaults_netAlways(type) ? 1u : 0u;
    npc->net_id = i32_sat(tr_npc_defaults_netID(type));
    vec = tr_npc_defaults_netOffset(type);
    npc->net_offset.x = tr_npc_f32_from_bits(vec.x.bits);
    npc->net_offset.y = tr_npc_f32_from_bits(vec.y.bits);
    npc->net_shimmer = tr_npc_defaults_netShimmer(type) ? 1u : 0u;
    npc->net_skip = i32_sat(tr_npc_defaults_netSkip(type));
    npc->net_spam = i32_sat(tr_npc_defaults_netSpam(type));
    npc->net_stream = i32_sat(tr_npc_defaults_netStream(type));
    npc->net_update = tr_npc_defaults_netUpdate(type) ? 1u : 0u;
    npc->net_update2 = tr_npc_defaults_netUpdate2(type) ? 1u : 0u;
    npc->no_gravity = tr_npc_defaults_noGravity(type) ? 1u : 0u;
    npc->no_tile_collide = tr_npc_defaults_noTileCollide(type) ? 1u : 0u;
    npc->npc_slots = tr_npc_defaults_npcSlots(type);
    npc->oiled = tr_npc_defaults_oiled(type) ? 1u : 0u;
    npc->old_direction = i32_sat(tr_npc_defaults_oldDirection(type));
    npc->old_direction_y = i32_sat(tr_npc_defaults_oldDirectionY(type));
    npc->old_home_tile_x = i32_sat(tr_npc_defaults_oldHomeTileX(type));
    npc->old_home_tile_y = i32_sat(tr_npc_defaults_oldHomeTileY(type));
    npc->old_homeless = tr_npc_defaults_oldHomeless(type) ? 1u : 0u;
    npc->old_target = i32_sat(tr_npc_defaults_oldTarget(type));
    vec = tr_npc_defaults_oldPosition(type);
    npc->old_position.x = tr_npc_f32_from_bits(vec.x.bits);
    npc->old_position.y = tr_npc_f32_from_bits(vec.y.bits);
    vec = tr_npc_defaults_oldVelocity(type);
    npc->old_velocity.x = tr_npc_f32_from_bits(vec.x.bits);
    npc->old_velocity.y = tr_npc_f32_from_bits(vec.y.bits);
    npc->on_fire = tr_npc_defaults_onFire(type) ? 1u : 0u;
    npc->on_fire2 = tr_npc_defaults_onFire2(type) ? 1u : 0u;
    npc->on_fire3 = tr_npc_defaults_onFire3(type) ? 1u : 0u;
    npc->on_frost_burn = tr_npc_defaults_onFrostBurn(type) ? 1u : 0u;
    npc->on_frost_burn2 = tr_npc_defaults_onFrostBurn2(type) ? 1u : 0u;
    npc->poisoned = tr_npc_defaults_poisoned(type) ? 1u : 0u;
    vec = tr_npc_defaults_position(type);
    npc->position.x = tr_npc_f32_from_bits(vec.x.bits);
    npc->position.y = tr_npc_f32_from_bits(vec.y.bits);
    npc->rarity = i32_sat(tr_npc_defaults_rarity(type));
    npc->real_life = i32_sat(tr_npc_defaults_realLife(type));
    npc->reflects_projectiles = tr_npc_defaults_reflectsProjectiles(type) ? 1u : 0u;
    npc->release_owner = (int16_t)i32_sat(tr_npc_defaults_releaseOwner(type));
    npc->rotation = tr_npc_defaults_rotation(type);
    npc->scale = tr_npc_defaults_scale(type);
    npc->set_frame_size = tr_npc_defaults_setFrameSize(type) ? 1u : 0u;
    npc->shadow_flame = tr_npc_defaults_shadowFlame(type) ? 1u : 0u;
    npc->shimmer_movement_speed = tr_npc_defaults_shimmerMovementSpeed(type);
    npc->shimmer_transparency = tr_npc_defaults_shimmerTransparency(type);
    npc->shimmer_wet = tr_npc_defaults_shimmerWet(type) ? 1u : 0u;
    npc->shimmering = tr_npc_defaults_shimmering(type) ? 1u : 0u;
    npc->soul_drain = tr_npc_defaults_soulDrain(type) ? 1u : 0u;
    npc->sound_delay = i32_sat(tr_npc_defaults_soundDelay(type));
    npc->sprite_direction = i32_sat(tr_npc_defaults_spriteDirection(type));
    npc->stair_fall = tr_npc_defaults_stairFall(type) ? 1u : 0u;
    npc->stats_are_scaled_for_this_many_players =
        i32_sat(tr_npc_defaults_statsAreScaledForThisManyPlayers(type));
    npc->step_speed = tr_npc_defaults_stepSpeed(type);
    npc->stinky = tr_npc_defaults_stinky(type) ? 1u : 0u;
    npc->strength_multiplier = tr_npc_defaults_strengthMultiplier(type);
    npc->taken_damage_multiplier = tr_npc_defaults_takenDamageMultiplier(type);
    npc->target = i32_sat(tr_npc_defaults_target(type));
    {
        tr_npc_rect_t r = tr_npc_defaults_targetRect(type);
        npc->target_rect.x = i32_sat(r.x);
        npc->target_rect.y = i32_sat(r.y);
        npc->target_rect.w = i32_sat(r.width);
        npc->target_rect.h = i32_sat(r.height);
    }
    npc->teleport_style = i32_sat(tr_npc_defaults_teleportStyle(type));
    npc->teleport_time = tr_npc_defaults_teleportTime(type);
    npc->teleporting = tr_npc_defaults_teleporting(type) ? 1u : 0u;
    npc->tentacle_spiked = tr_npc_defaults_tentacleSpiked(type) ? 1u : 0u;
    npc->time_left = i32_sat(tr_npc_defaults_timeLeft(type));
    npc->town_npc = tr_npc_defaults_townNPC(type) ? 1u : 0u;
    npc->town_npc_variation_index = i32_sat(tr_npc_defaults_townNpcVariationIndex(type));
    npc->trap_immune = tr_npc_defaults_trapImmune(type) ? 1u : 0u;
    npc->type = i32_sat(tr_npc_defaults_type(type));
    npc->value = tr_npc_defaults_value(type);
    npc->vanilla_gravity = tr_npc_defaults_vanillaGravity(type);
    npc->vanilla_max_fall_speed = tr_npc_defaults_vanillaMaxFallSpeed(type);
    vec = tr_npc_defaults_velocity(type);
    npc->velocity.x = tr_npc_f32_from_bits(vec.x.bits);
    npc->velocity.y = tr_npc_f32_from_bits(vec.y.bits);
    npc->venom = tr_npc_defaults_venom(type) ? 1u : 0u;
    npc->water_movement_speed = tr_npc_defaults_waterMovementSpeed(type);
    npc->wet = tr_npc_defaults_wet(type) ? 1u : 0u;
    npc->wet_count = u8_from_i64(tr_npc_defaults_wetCount(type));
    npc->who_am_i = i32_sat(tr_npc_defaults_whoAmI(type));
    npc->width = i32_sat(tr_npc_defaults_width(type));

    n = tr_npc_defaults_ai_count(type);
    if (n > 4)
        n = 4;
    for (i = 0; i < n; i++)
        npc->ai[i] = tr_npc_defaults_ai_at(type, i);
    n = tr_npc_defaults_localAI_count(type);
    if (n > 4)
        n = 4;
    for (i = 0; i < n; i++)
        npc->local_ai[i] = tr_npc_defaults_localAI_at(type, i);
    n = tr_npc_defaults_buffImmune_count(type);
    if (n > 355)
        n = 355;
    for (i = 0; i < n; i++)
        npc->buff_immune[i] = tr_npc_defaults_buffImmune_at(type, i) ? 1u : 0u;
    n = tr_npc_defaults_buffTime_count(type);
    if (n > 20)
        n = 20;
    for (i = 0; i < n; i++)
        npc->buff_time[i] = i32_sat(tr_npc_defaults_buffTime_at(type, i));
    n = tr_npc_defaults_buffType_count(type);
    if (n > 20)
        n = 20;
    for (i = 0; i < n; i++)
        npc->buff_type[i] = i32_sat(tr_npc_defaults_buffType_at(type, i));
    n = tr_npc_defaults_immune_count(type);
    if (n > 256)
        n = 256;
    for (i = 0; i < n; i++)
        npc->immune[i] = i32_sat(tr_npc_defaults_immune_at(type, i));
    n = tr_npc_defaults_oldPos_count(type);
    if (n > 10)
        n = 10;
    for (i = 0; i < n; i++) {
        vec = tr_npc_defaults_oldPos_at(type, i);
        npc->old_pos[i].x = tr_npc_f32_from_bits(vec.x.bits);
        npc->old_pos[i].y = tr_npc_f32_from_bits(vec.y.bits);
    }
    n = tr_npc_defaults_oldRot_count(type);
    if (n > 10)
        n = 10;
    for (i = 0; i < n; i++)
        npc->old_rot[i] = tr_npc_defaults_oldRot_at(type, i);
    n = tr_npc_defaults_playerInteraction_count(type);
    if (n > 256)
        n = 256;
    for (i = 0; i < n; i++)
        npc->player_interaction[i] = tr_npc_defaults_playerInteraction_at(type, i) ? 1u : 0u;
    n = tr_npc_defaults_streamPlayer_count(type);
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++)
        npc->stream_player[i] = i32_sat(tr_npc_defaults_streamPlayer_at(type, i));

    if (tr_tick_sim_intern(sim, "", 0, &npc->given_name) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "SetDefaults GivenName intern NPC.cs 2788");
    /* Field initializers SetDefaults does not overwrite. NPC.cs 112, 462. */
    npc->direction_y = 1;
    npc->last_interaction = 255;
    /* oldPos / oldRot are zeroed for the whole TrailCacheLength, including
     * the checkpoint array past the typed prefix. NPC.cs 2711-2716. */
    if (npc >= sim->npcs && npc < sim->npcs + TR_TICK_SIM_NPC_CAP) {
        int32_t want = type >= 0 ? tr_npc_sets_trail_cache_length(type) : 10;
        int trc = tr_npc_trail_resize_ck(sim, (int32_t)(npc - sim->npcs), want);
        if (trc != TR_TICK_OK)
            return trc;
        tr_npc_trail_reset_ck(sim, (int32_t)(npc - sim->npcs));
    }
    return TR_TICK_OK;
}


typedef struct {
    float life;
    float damage;
    float money;
    float knock;
    int expert;
    int journey;
} game_mode_t;

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    /* identity.game_mode is the oracle's Main.GameMode. */
    const tr_ck_json_t *id;
    int32_t i;

    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (id->keys[i] && strcmp(id->keys[i], "game_mode") == 0
            && id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
    }
    return 0;
}

static int game_mode_read(const tr_tick_sim_t *sim, game_mode_t *gm)
{
    /* Main._currentGameModeInfo. The checkpoint schema stores it as an
     * empty object; identity.game_mode picks the GameModeData (oracle patch
     * 0081 restores it). NormalMode has every enemy multiplier 1
     * (GameModeData.cs 9-37); expert, master and journey only set flags
     * here because ScaleStats fails closed on them. */
    int mode = identity_game_mode(sim);

    memset(gm, 0, sizeof(*gm));
    gm->life = 1.0f;
    gm->damage = 1.0f;
    gm->money = 1.0f;
    gm->knock = 1.0f;
    gm->expert = (mode == 1 || mode == 2 || sim->world.override_for_expert_mode) ? 1 : 0;
    gm->journey = mode == 3;
    return 1;
}

static int apply_live_scale(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.ScaleStats NPC.cs 11690-11733 with the world's GameModeData.
     * Normal, non-journey only. The defaults table is the raw 1x
     * SetDefaults. Fixtures recorded before oracle patch 0081 spawned with
     * 0x multipliers and no longer match natural spawns. */
    game_mode_t gm;
    int projectile_npc = npc->type >= 0 && tr_npc_sets_projectile_npc(npc->type);

    (void)game_mode_read(sim, &gm);
    if (!(npc->type >= 0 && tr_npc_sets_needs_expert_scaling(npc->type))
        && (npc->life_max <= 5 || npc->damage == 0 || npc->friendly
            || npc->town_npc))
        return TR_TICK_OK;
    if (gm.expert || gm.journey || sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ScaleStats expert/journey/getGoodWorld NPC.cs 11706");
    if (npc->net_id >= -65 && npc->net_id <= -11 && npc->net_id != -14
        && npc->net_id != -15 && tr_npc_defaults_index(npc->type) >= 0) {
        /* SetDefaultsFromNetId flag false (NPC.cs 1903-2584): ScaleStats ran
         * on the base type, then life/damage/value are scaled by `scale`
         * with no second clamp. */
        int32_t l0 = (int32_t)((float)tr_npc_defaults_lifeMax(npc->type) * gm.life);
        int32_t d0 = (int32_t)((float)tr_npc_defaults_damage(npc->type) * gm.damage);
        float v0 = (float)(int32_t)(tr_npc_defaults_value(npc->type) * gm.money);

        if (l0 < 6)
            l0 = 6;
        npc->life_max = (int32_t)((float)l0 * npc->scale);
        npc->damage = (int32_t)((float)d0 * npc->scale);
        npc->value = (float)(int32_t)(v0 * npc->scale);
        npc->knock_back_resist *= gm.knock;
        npc->life = npc->life_max;
        npc->def_damage = npc->damage;
        npc->def_defense = npc->defense;
        return TR_TICK_OK;
    }
    if (!projectile_npc) {
        npc->value = (float)(int32_t)(npc->value * gm.money);
        npc->life_max = (int32_t)((float)npc->life_max * gm.life);
    }
    npc->damage = (int32_t)((float)npc->damage * gm.damage);
    npc->knock_back_resist *= gm.knock;
    if (!projectile_npc && npc->life_max < 6)
        npc->life_max = 6;
    npc->life = npc->life_max;
    npc->def_damage = npc->damage;
    npc->def_defense = npc->defense;
    return TR_TICK_OK;
}

int tr_npc_can_release_npcs(const tr_tick_sim_t *sim, int32_t who)
{
    /* NPC.CanReleaseNPCs. NPC.cs 61111-61137. */
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;

    if (!sim)
        return 0;
    num = 0.7f;
    if (sim->world.net_mode != 1)
        num += 0.05f;
    num2 = 0;
    num3 = 0;
    for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (i < sim->npc_count && sim->npcs[i].active) {
            num3++;
            if (sim->npcs[i].release_owner == (int16_t)who)
                num2++;
        }
    }
    num4 = 0;
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (i < sim->player_count && sim->players[i].active)
            num4++;
    }
    if (num4 == 0)
        return 0;
    num5 = (int32_t)(200.0f * num / (float)num4);
    if ((float)num3 < 200.0f * num && num2 < num5)
        return 1;
    return 0;
}

int tr_npc_new(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t start,
               float ai0, float ai1, float ai2, float ai3, int32_t target,
               int32_t *out_slot)
{
    int32_t slot;
    tr_tick_npc_t *npc;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;
    int rc;

    if (!sim || !out_slot)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "NPC.NewNPC has no sim");
    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented getGoodWorld NewNPC remap NPC.cs 65245");
    }
    slot = tr_npc_get_available_slot(sim, type, start);
    if (slot < 0) {
        /* Main.maxNPCs full case. NPC.cs 65281. */
        *out_slot = TR_TICK_CS_MAX_NPCS;
        return TR_TICK_OK;
    }
    if (slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "NewNPC slot %d", slot);
    if (slot >= sim->npc_count)
        sim->npc_count = slot + 1;
    npc = &sim->npcs[slot];
    rc = apply_set_defaults(sim, npc, type);
    if (rc != TR_TICK_OK)
        return rc;
    rc = apply_live_scale(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->who_am_i = slot;
    rc = give_town_unique_data(sim, npc, type);
    if (rc != TR_TICK_OK)
        return rc;
    npc->position.x = (float)x - (float)(npc->width / 2);
    npc->position.y = (float)y - (float)npc->height;
    npc->active = 1;
    npc->time_left = (int32_t)((double)sim->world.npc_active_time * 1.25);
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x;
    pos.y = npc->position.y;
    wet = tr_collision_wet_collision(&ctx, pos, npc->width, npc->height);
    if (wet < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "NewNPC WetCollision NPC.cs 65263");
    npc->wet = wet ? 1u : 0u;
    /* WetCollision writes the Collision.honey / shimmer statics. Collision.cs
     * 1139-1178 (critters lane). */
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    npc->ai[0] = ai0;
    npc->ai[1] = ai1;
    npc->ai[2] = ai2;
    npc->ai[3] = ai3;
    npc->target = target;
    /* Type 50 announces via Main.NewText / BroadcastChatMessage. NPC.cs 65269.
     * netMode 0 NewText is chat + PlaySound; both are presentation. dedServ
     * PlaySound returns before RNG. Culled. Overlap: npc-spawn-boss. */
    *out_slot = slot;
    return TR_TICK_OK;
}

int tr_npc_set_defaults_keep_place(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    float px;
    float py;
    int32_t who;
    int32_t old_w;
    int32_t old_h;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "SetDefaults keep-place has no npc");
    px = npc->position.x;
    py = npc->position.y;
    who = npc->who_am_i;
    old_w = npc->width;
    old_h = npc->height;
    rc = apply_set_defaults(sim, npc, type);
    if (rc != TR_TICK_OK)
        return rc;
    rc = apply_live_scale(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    /* Net-id SetDefaults_ForNetId passes sizeScaleOverride, which recenters
     * from the base type's own hitbox (width * scale after the base
     * SetDefaults reset), not the hitbox the NPC had before the call.
     * NPC.cs 11405-11417. Positive Type SetDefaults does not. */
    if (type < 0) {
        int32_t base = (int32_t)tr_npc_defaults_type(type);
        int32_t bw = old_w;
        int32_t bh = old_h;

        /* The defaults table holds sizes after the base SetDefaults scaled
         * them, so they are num3/num4 as they are. NPC.cs 11406-11407. */
        if (tr_npc_defaults_index(base) >= 0) {
            bw = (int32_t)tr_npc_defaults_width(base);
            bh = (int32_t)tr_npc_defaults_height(base);
        }
        {
            /* The variant's own table size is (int)(raw * override) with the
             * 16/32 bump, except -15, which sets height = 44 after the
             * recentre (NPC.cs 2062); its placed height is (int)(40 * 1.15). */
            int32_t ws = npc->width;
            int32_t hs = npc->height;
            if (type == -15) {
                if (tr_npc_defaults_scale(base) != 1.0f)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SetDefaults -15 base scale NPC.cs 2054");
                hs = (int32_t)((float)tr_npc_defaults_height(base) * npc->scale);
                if (hs == 16 || hs == 32)
                    hs++;
            }
            npc->position.x = px + (float)(bw / 2) - (float)(ws / 2);
            npc->position.y = py + (float)bh - (float)hs;
        }
    } else {
        npc->position.x = px;
        npc->position.y = py;
    }
    npc->who_am_i = who;
    npc->active = 1;
    return TR_TICK_OK;
}
