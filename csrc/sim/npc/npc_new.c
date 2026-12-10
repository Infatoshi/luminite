/* NPC.NewNPC, GetAvailableNPCSlot, and SetDefaults via the generated table.
 * Oracle: NPC.cs 65240-65306 and SetDefaults 2649-11456. */

#include "terraria/npc/npc.h"
#include "terraria/tables/texture_sizes.h"

#include "terraria/collision_tile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "town_npc_names.inc"

/* NPC.getNewNPCNameInner NPC.cs 1489-1574: the name category per type; NULL
 * is "" (an empty list, no genRand draw). */
static const char *town_name_category(int32_t type)
{
    switch (type) {
    case 17: return "MerchantNames";
    case 18: return "NurseNames";
    case 19: return "ArmsDealerNames";
    case 20: return "DryadNames";
    case 22: return "GuideNames";
    case 38: return "DemolitionistNames";
    case 54: return "ClothierNames";
    case 107: return "GoblinTinkererNames";
    case 108: return "WizardNames";
    case 124: return "MechanicNames";
    case 160: return "TruffleNames";
    case 178: return "SteampunkerNames";
    case 207: return "DyeTraderNames";
    case 208: return "PartyGirlNames";
    case 209: return "CyborgNames";
    case 227: return "PainterNames";
    case 228: return "WitchDoctorNames";
    case 229: return "PirateNames";
    case 353: return "StylistNames";
    case 368: return "TravelingMerchantNames";
    case 369: return "AnglerNames";
    case 453: return "SkeletonMerchantNames";
    case 441: return "TaxCollectorNames";
    case 550: return "BartenderNames";
    case 588: return "GolferNames";
    case 633: return "BestiaryGirlNames";
    case 663: return "PrincessNames";
    case 637: return "CatNames_Siamese";
    case 638: return "DogNames_Labrador";
    case 656: return "BunnyNames_White";
    case 670: return "SlimeNames_Blue";
    case 678: return "SlimeNames_Green";
    case 679: return "SlimeNames_Old";
    case 680: return "SlimeNames_Purple";
    case 681: return "SlimeNames_Rainbow";
    case 682: return "SlimeNames_Red";
    case 683: return "SlimeNames_Yellow";
    case 684: return "SlimeNames_Copper";
    default: return NULL;
    }
}

static int town_name_list(const char *cat, const char *const **names, int32_t *n)
{
    size_t k;
    *names = NULL;
    *n = 0;
    if (!cat)
        return 0;
    for (k = 0; k < sizeof(k_tn_cats) / sizeof(k_tn_cats[0]); k++)
        if (strcmp(k_tn_cats[k].cat, cat) == 0) {
            *names = k_tn_cats[k].names;
            *n = k_tn_cats[k].n;
            return 1;
        }
    return 0;
}

/* NPC.getNewNPCName NPC.cs 1466-1480 (NPCLoader.ModifyNPCNameList is
 * empty without mods): genRand.Next(count) from the category, "" when the
 * list is empty. Also LanguageManager.RandomFromCategory with genRand
 * (Localization/LanguageManager.cs 369-378) for a named category. */
static const char *town_pick_name(tr_tick_sim_t *sim, const char *cat)
{
    const char *const *names;
    int32_t n;
    int32_t idx;
    if (!town_name_list(cat, &names, &n) || n <= 0)
        return "";
    idx = tr_rng_next_max(&sim->gen_rand, n, 1477u);
    if (idx < 0 || idx >= n)
        return NULL;
    return names[idx];
}

/* TownNPCProfiles._townNPCProfiles GameContent/TownNPCProfiles.cs 45-86:
 * 1 legacy / stacked / transformable (RollVariation 0, the name is
 * getNewNPCName again), 2 variant pets, 0 no profile. */
static int town_profile_kind(int32_t type)
{
    switch (type) {
    case 22: case 20: case 19: case 107: case 160: case 208: case 228: case 550:
    case 369: case 54: case 209: case 38: case 207: case 588: case 124: case 17:
    case 18: case 227: case 229: case 142: case 178: case 353: case 441: case 108:
    case 663: case 633: case 37: case 453: case 368:
    case 670: case 678: case 679: case 680: case 681: case 682: case 683: case 684:
        return 1;
    case 637: case 638: case 656:
        return 2;
    default:
        return 0;
    }
}

/* NPC.RerollVariationForNPCType NPC.cs 65356-65365 and RerollVariation
 * 65367-65393 for the license pets (637 cat, 638 dog, 656 bunny, the only
 * callers: UnlockOrExchangePet). VariantNPCProfile.RollVariation is
 * Main.rand.Next(6) up to 100 times until the variant changes, then
 * GetNameForVariant draws the name on genRand (Profiles.cs 159-160). The
 * PetExchange particles are skipped on the dedicated server
 * (ParticleOrchestrator.cs 59). */
int tr_npc_reroll_variation_for_type(tr_tick_sim_t *sim, int32_t type, int *changed)
{
    static const char *const k_cat[6] = { "Siamese", "Black", "OrangeTabby", "RussianBlue",
                                          "Silver", "White" };
    static const char *const k_dog[6] = { "Labrador", "PitBull", "Beagle", "Corgi",
                                          "Dalmation", "Husky" };
    static const char *const k_bunny[6] = { "White", "Angora", "Dutch", "Flemish", "Lop",
                                            "Silver" };
    tr_tick_npc_t *npc = NULL;
    int32_t i, num, num2 = 0;
    char cat[48];
    const char *name;

    *changed = 0;
    for (i = 0; i < 200 && i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type) {
            npc = &sim->npcs[i];
            break;
        }
    if (!npc)
        return TR_TICK_OK;
    if (town_profile_kind(npc->type) != 2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RerollVariation type=%d NPC.cs 65369",
                                (int)npc->type);
    num = npc->town_npc_variation_index;
    while (num2++ < 100 && npc->town_npc_variation_index == num)
        npc->town_npc_variation_index = tr_rng_next_max(&sim->main_rand, 6, 159u);
    if (num == npc->town_npc_variation_index)
        return TR_TICK_OK;
    if (npc->town_npc_variation_index < 0 || npc->town_npc_variation_index >= 6)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RerollVariation %d",
                                (int)npc->town_npc_variation_index);
    snprintf(cat, sizeof(cat), "%sNames_%s",
             npc->type == 637 ? "Cat" : npc->type == 638 ? "Dog" : "Bunny",
             (npc->type == 637 ? k_cat : npc->type == 638 ? k_dog
                                                           : k_bunny)[npc->town_npc_variation_index]);
    name = town_pick_name(sim, cat);
    if (!name)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RerollVariation name Profiles.cs 160");
    if (tr_tick_sim_intern(sim, name, (int32_t)strlen(name), &npc->given_name) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RerollVariation intern NPC.cs 65381");
    npc->life = npc->life_max;
    *changed = 1;
    return TR_TICK_OK;
}

/* NPC.GiveTownUniqueDataToNPCsThatNeedIt NPC.cs 65318-65332 with
 * Profiles.VariantNPCProfile RollVariation / GetNameForVariant
 * (GameContent/Profiles.cs 126-160). */
int tr_npc_give_town_unique_data(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    static const char *const k_cat[6] = { "Siamese", "Black", "OrangeTabby", "RussianBlue",
                                          "Silver", "White" };
    static const char *const k_dog[6] = { "Labrador", "PitBull", "Beagle", "Corgi",
                                          "Dalmation", "Husky" };
    static const char *const k_bunny[6] = { "White", "Angora", "Dutch", "Flemish", "Lop",
                                            "Silver" };
    const char *name;
    int kind;
    size_t nlen;

    if (!(npc->town_npc || (type >= 0 && tr_npc_sets_spawns_with_custom_name(type))
          || (type >= 0 && tr_npc_sets_acts_like_town_npc(type))))
        return TR_TICK_OK;
    name = town_pick_name(sim, town_name_category(type));
    if (!name)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "GiveTownUniqueData name index NPC.cs 1477");
    kind = town_profile_kind(type);
    npc->town_npc_variation_index = 0;
    if (kind == 1) {
        name = town_pick_name(sim, town_name_category(type));
        if (!name)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "GiveTownUniqueData name index NPC.cs 1477");
    } else if (kind == 2) {
        char cat[48];
        const char *base = type == 637 ? "Cat" : type == 638 ? "Dog" : "Bunny";
        const char *const *vars = type == 637 ? k_cat : type == 638 ? k_dog : k_bunny;
        int32_t v = tr_rng_next_max(&sim->main_rand, 6, 159u);
        if (v < 0 || v >= 6)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "RollVariation %d", (int)v);
        npc->town_npc_variation_index = v;
        snprintf(cat, sizeof(cat), "%sNames_%s", base, vars[v]);
        name = town_pick_name(sim, cat);
        if (!name)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "GiveTownUniqueData name index Profiles.cs 160");
    }
    nlen = strlen(name);
    if (tr_tick_sim_intern(sim, name, (int32_t)nlen, &npc->given_name) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GiveTownUniqueData intern NPC.cs 65318");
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

static int seed_adjustments(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type);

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
    return seed_adjustments(sim, npc, type);
}



/* NPC.getZenithSeedAdjustmentsBeforeEverything NPC.cs 11528-11533. */
static void zenith_adjustments(tr_tick_npc_t *npc)
{
    if ((uint32_t)(npc->type - 125) <= 6u || npc->type == 139)
        npc->life_max = (int32_t)((float)npc->life_max * 0.8f);
}

/* NPC.getTenthAnniversaryAdjustments NPC.cs 11458-11526: the scale factor
 * per type, 0 when the type is not listed. */
static float tenth_anniversary_factor(int32_t type)
{
    switch (type) {
    case 4: case 13: case 14: case 15: case 266: case 267: case 35: case 36:
    case 222: case 113: case 114: case 115: case 116: case 134: case 135:
    case 136: case 139: case 125: case 126: case 127: case 128: case 129:
    case 130: case 131: case 370: case 636: case 422: case 493: case 507:
    case 517:
        return 0.5f;
    default:
        return 0.0f;
    }
}

/* NPC.getGoodAdjustments NPC.cs 11535-11642. Returns 0 for an unlisted type
 * (the early return at 11633). */
static int get_good_adjustments(tr_tick_npc_t *npc)
{
    switch (npc->type) {
    case 13: npc->scale *= 1.35f; npc->defense += 2; break;
    case 14: case 15: npc->scale *= 1.4f; npc->defense += 2; break;
    case 35: npc->scale *= 1.25f; break;
    case 36: npc->scale *= 1.15f; break;
    case 113: case 114:
        npc->scale *= 0.65f;
        npc->life_max = (int32_t)((double)npc->life_max * 1.5);
        npc->defense += 3;
        break;
    case 115: case 116: npc->scale *= 1.4f; break;
    case 222: npc->scale *= 1.2f; break;
    case 245: case 246: case 247: case 248:
        npc->can_display_buffs = 0;
        npc->scale *= 0.5f;
        break;
    case 249: npc->scale *= 0.5f; break;
    case 262: npc->scale *= 1.3f; break;
    case 266:
        npc->defense = (int32_t)((double)npc->defense * 1.5);
        npc->damage = (int32_t)((double)npc->damage * 1.2);
        npc->scale *= 1.1f;
        break;
    case 125: case 126: npc->scale *= 0.8f; break;
    case 127: case 128: case 129: case 130: case 131: npc->scale *= 1.1f; break;
    case 134: case 135: case 136: npc->scale *= 1.3f; break;
    case 139: npc->scale *= 1.6f; break;
    default: return 0;
    }
    return 1;
}

/* SetDefaults NPC.cs 11440-11446, after the hitbox scale (11419-11420) the
 * defaults table already holds. The table is a normal-world dump, so the
 * secret-seed adjustments are applied here. Both helpers rescale the hitbox
 * by the new scale and skip it (restoring scale) for a bestiary dummy. */
static int seed_adjustments(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t type)
{
    float old_scale = npc->scale;
    int32_t old_life_max = npc->life_max;
    int resized = 0;

    if (type < 0) {
        int32_t base = (int32_t)tr_npc_defaults_type(type);

        if ((sim->world.zenith_world && ((uint32_t)(base - 125) <= 6u || base == 139))
            || (sim->world.get_good_world
                && (base == 13 || base == 14 || base == 15 || (base >= 35 && base <= 36)
                    || (base >= 113 && base <= 116) || base == 222
                    || (base >= 245 && base <= 249) || base == 262 || base == 266
                    || (base >= 125 && base <= 131) || (base >= 134 && base <= 136)
                    || base == 139))
            || (!sim->world.get_good_world && sim->world.tenth_anniversary_world
                && tenth_anniversary_factor(base) != 0.0f))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented seed adjustments on net base %d NPC.cs 11440",
                                    (int)base);
        return TR_TICK_OK;
    }
    if (sim->world.zenith_world)
        zenith_adjustments(npc);
    if (sim->world.get_good_world) {
        resized = get_good_adjustments(npc);
    } else if (sim->world.tenth_anniversary_world) {
        float k = tenth_anniversary_factor(npc->type);

        if (k != 0.0f) {
            npc->scale *= k;
            resized = 1;
        }
    }
    if (resized) {
        if (npc->is_a_bestiary_icon_dummy) {
            npc->scale = old_scale;
        } else {
            npc->width = (int32_t)((float)npc->width * npc->scale);
            npc->height = (int32_t)((float)npc->height * npc->scale);
        }
    }
    /* life = lifeMax runs again after ScaleStats (NPC.cs 11447). */
    if (npc->life_max != old_life_max)
        npc->life = npc->life_max;
    return TR_TICK_OK;
}

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    /* identity.game_mode is the oracle's Main.GameMode. */
    const tr_ck_json_t *id;
    int32_t i;

    if (sim && sim->game_mode_override >= 0)
        return sim->game_mode_override;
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

/* Stats one ScaleStats pass reads and writes. */
typedef struct {
    int32_t type;
    int32_t life_max;
    int32_t damage;
    int32_t defense;
    float value;
    float kbr;
    float scale;
    int boss;
    int is_expert;
} scale_fields_t;

static int scale_any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs. NPC.cs 73327-73334. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static void expert_tweaks(const tr_tick_sim_t *sim, scale_fields_t *f)
{
    /* NPC.ScaleStats_ApplyExpertTweaks NPC.cs 11814-11854. */
    int flag = f->type >= 0 && tr_npc_sets_projectile_npc(f->type);
    int flag2 = !tr_npc_sets_dont_do_hardmode_scaling(f->type);

    if (sim->world.get_good_world) {
        /* NPC.cs 11818-11827. */
        if ((f->type == 24 || f->type == 25) && scale_any_npcs(sim, 113))
            flag2 = 0;
        if ((f->type == 32 || f->type == 33) && scale_any_npcs(sim, 35))
            flag2 = 0;
        if (f->type == 6 && scale_any_npcs(sim, 13))
            flag2 = 0;
    }

    if (flag2 && sim->world.hard_mode && !f->boss && f->life_max < 1000) {
        int32_t num = f->damage + f->defense + f->life_max / 4;
        int32_t num2 = 80;

        if (num == 0)
            num = 1;
        if (sim->world.npc_downed_plant_boss)
            num2 += 20;
        if (num < num2) {
            float num3 = (float)(num2 / num); /* int / int */

            f->damage = (int32_t)((double)((float)f->damage * num3) * 0.9);
            if (!flag) {
                f->defense = (int32_t)((float)f->defense * num3);
                f->life_max = (int32_t)((double)((float)f->life_max * num3) * 1.1);
                f->value = (float)(int32_t)((double)(f->value * num3) * 0.8);
            }
        }
    }
    if (f->type == 210 || f->type == 211) {
        f->damage = (int32_t)((float)f->damage * 0.6f);
        f->life_max = (int32_t)((float)f->life_max * 0.8f);
        f->defense = (int32_t)((float)f->defense * 0.8f);
    }
}

#define LM_D(k) f->life_max = (int32_t)((double)f->life_max * (k) * (double)balance * (double)ba)
#define DM_D(k) f->damage = (int32_t)((double)f->damage * (k))

static int multiplayer_stats(tr_tick_sim_t *sim, scale_fields_t *f, int32_t num_players,
                             float balance, float boost, float ba)
{
    /* NPC.ScaleStats_ApplyMultiplayerStats NPC.cs 11872-12128 (single
     * player: numPlayers 1, balance 1, boost 0.35). */
    int32_t t = f->type, num = num_players - 1;
    float num5;

    if (t == 5)
        f->life_max = (int32_t)((float)f->life_max * 0.75f * ba);
    if (t == 4)
        f->life_max = (int32_t)((double)f->life_max * 0.65 * (double)balance * (double)ba);
    if (t >= 13 && t <= 15) {
        LM_D(0.7);
        if (t == 13)
            DM_D(1.1);
        if (t == 14)
            DM_D(0.8);
        if (t == 15)
            DM_D(0.8);
        f->scale *= 1.2f;
        f->defense += 2;
    }
    if (t == 266 || t == 267) {
        float num2;

        LM_D(0.85);
        DM_D(0.9);
        f->scale *= 1.05f;
        for (num2 = 1.0f; num2 < balance; num2 += 0.34f) {
            if ((double)f->kbr < 0.1) {
                f->kbr = 0.0f;
                break;
            }
            f->kbr *= 0.8f;
        }
    }
    if (t == 50) {
        LM_D(0.7);
        DM_D(0.8);
    }
    if (t == 471)
        f->life_max = (int32_t)((double)f->life_max * 0.85 * (double)(balance * 2.0f + 1.0f) / 3.0);
    if (t == 472) {
        f->life_max = (int32_t)((double)f->life_max * 0.85 * (double)(balance + 1.0f) / 2.0);
        DM_D(0.8);
    }
    if (t == 222) {
        LM_D(0.7);
        DM_D(0.9);
    }
    if (t == 210 || t == 211)
        f->life_max = (int32_t)((double)f->life_max * 0.75);
    if (t == 35) {
        f->life_max = (int32_t)((float)f->life_max * balance * ba);
        DM_D(1.1);
    } else if (t == 36) {
        LM_D(1.3);
        DM_D(1.1);
    }
    if (t == 668)
        LM_D(0.85);
    if (t == 113 || t == 114) {
        f->defense += 6;
        LM_D(0.7);
        DM_D(1.5);
    } else if (t == 115) {
        f->life_max = (int32_t)((double)f->life_max * 0.7 * (double)balance);
        if (num_players > 4)
            f->kbr = 0.0f;
        else if (num_players > 1)
            f->kbr *= 1.0f - boost;
        f->defense += 6;
    } else if (t == 116) {
        f->life_max = (int32_t)((double)f->life_max * 0.7 * (double)balance);
        if (num_players > 4)
            f->kbr = 0.0f;
        else if (num_players > 1)
            f->kbr *= 1.0f - boost;
    } else if (t == 117 || t == 118 || t == 119) {
        f->life_max = (int32_t)((double)f->life_max * 0.8);
    }
    if (t == 657)
        f->life_max = (int32_t)((float)f->life_max * 0.8f * balance * ba);
    if (t >= 658 && t <= 660)
        f->life_max = (int32_t)((float)f->life_max * 0.75f * balance * ba);
    if (t >= 134 && t <= 136) {
        LM_D(0.75);
        if (t == 134)
            f->damage *= 2;
        if (t == 135)
            DM_D(0.85);
        if (t == 136)
            DM_D(0.85);
        f->scale *= 1.05f;
    } else if (t == 139) {
        f->life_max = (int32_t)((double)f->life_max * 0.75 * (double)(balance * 2.0f + 1.0f) / 3.0);
        DM_D(0.8);
        f->scale *= 1.05f;
    }
    if (t >= 127 && t <= 131) {
        LM_D(0.75);
        DM_D(0.85);
    }
    if (t >= 125 && t <= 126) {
        LM_D(0.75);
        DM_D(0.85);
    }
    if (t == 262) {
        LM_D(0.7);
        DM_D(1.15);
    } else if (t == 264) {
        f->life_max = (int32_t)((float)f->life_max * balance * ba);
        DM_D(1.15);
    }
    if (t == 636) {
        LM_D(0.7);
        DM_D(1.15);
    }
    if (t >= 245 && t <= 249) {
        LM_D(0.75);
        DM_D(0.8);
    }
    if (t == 370) {
        LM_D(0.65);
        DM_D(0.7);
    } else if (t == 371 || t == 372 || t == 373) {
        if (t != 371)
            f->life_max = (int32_t)((double)f->life_max * 0.75);
        DM_D(0.75);
    }
    if (t == 439 || t == 440 || (t >= 454 && t <= 459) || t == 522 || t == 523) {
        if (t != 522)
            f->life_max = (int32_t)((float)f->life_max * 0.75f * balance * ba);
        DM_D(0.75);
    }
    if (t == 397 || t == 396 || t == 398) {
        LM_D(0.75);
        DM_D(0.75);
    }
    if (t == 551) {
        LM_D(0.75);
        DM_D(0.65);
    } else if (tr_npc_sets_belongs_to_invasion_old_ones_army(t)) {
        int32_t num3 = 7;
        float num4 = (balance * (float)(num3 - 1) + 1.0f) / (float)num3;

        f->life_max = (int32_t)((float)f->life_max * num4 * ba);
    }
    num5 = 1.0f + (float)num * 0.2f;
    switch (t) {
    case 305: case 306: case 307: case 308: case 309: case 310: case 311: case 312:
    case 313: case 314: case 326: case 329: case 330:
        f->life_max = (int32_t)((double)f->life_max * 0.75 * (double)num5);
        DM_D(0.75);
        break;
    case 315: case 325: case 327:
        f->life_max = (int32_t)((double)f->life_max * 0.65 * (double)ba);
        DM_D(0.75);
        break;
    default:
        break;
    }
    switch (t) {
    case 338: case 339: case 340: case 341: case 342: case 343: case 347: case 348:
    case 349: case 350: case 351: case 352:
        f->life_max = (int32_t)((double)f->life_max * 0.75 * (double)num5);
        DM_D(0.75);
        break;
    case 344: case 345: case 346:
        f->life_max = (int32_t)((double)f->life_max * 0.65 * (double)ba);
        DM_D(0.75);
        break;
    default:
        break;
    }
    if (sim->world.get_good_world) {
        /* NPC.cs L12107-L12122. */
        if (t == 6 && scale_any_npcs(sim, 13)) {
            f->life_max = (int32_t)((double)f->life_max * 1.5 * (double)ba);
            f->defense += 2;
        }
        if (t == 32 && scale_any_npcs(sim, 35)) {
            f->life_max = (int32_t)((double)f->life_max * 1.5 * (double)ba);
            f->defense += 6;
        }
        if (t == 24 && scale_any_npcs(sim, 113)) {
            f->life_max = (int32_t)((double)f->life_max * 1.5 * (double)ba);
            f->defense += 10;
        }
    }
    /* NPCLoader.ApplyDifficultyAndPlayerScaling is a no-op without mods. */
    return TR_TICK_OK;
}

#undef LM_D
#undef DM_D

/* Utils.Remap clamped (Utils.cs 224): Lerp(toMin, toMax,
 * GetLerpValue(fromMin, fromMax, v, clamped)). */
static float scale_remap_clamped(float v, float from_min, float from_max,
                                 float to_min, float to_max)
{
    float t = (v - from_min) / (from_max - from_min);

    if (t < 0.0f)
        t = 0.0f;
    if (t > 1.0f)
        t = 1.0f;
    return to_min + (to_max - to_min) * t;
}

/* DifficultySliderPower.StrengthMultiplierToGiveNPCs
 * (CreativePowers.cs 897-913): the slider remap rounded to the nearest
 * 1/20 (Math.Round, banker's rounding, hence nearbyintf). */
static float scale_difficulty_slider_strength(float slider)
{
    float s;

    if (slider <= 0.33f)
        s = scale_remap_clamped(slider, 0.0f, 0.33f, 0.5f, 1.0f);
    else
        s = scale_remap_clamped(slider, 0.33f, 1.0f, 1.0f, 3.0f);
    return nearbyintf(s * 20.0f) / 20.0f;
}

/* NPC.ScaleStats NPC.cs 11696-11707: the strength num for this mode,
 * including the journey getGoodWorld bump. */
static float scale_strength(const tr_tick_sim_t *sim, int mode)
{
    float strength = 1.0f;

    if (mode == 3 && sim->difficulty_slider.unlocked)
        strength = scale_difficulty_slider_strength(sim->difficulty_slider.value);
    if (mode == 3 && sim->world.get_good_world)
        strength += 1.0f;
    return strength;
}

static int scale_stats_fields(tr_tick_sim_t *sim, int mode, scale_fields_t *f)
{
    /* NPC.ScaleStats NPC.cs 11690-11733 for normal (0), expert (1), master
     * (2) and journey (3) with one active player (netMode 0). The caller
     * handles the early return and the life/def* writes. Journey takes the
     * DifficultySliderPower strength when unlocked (NPC.cs 11699-11703),
     * else 1. NPCStrengthHelper (NPCStrengthHelper.cs 5-46): difficulty =
     * 1 + expert + master + getGoodWorld (journey's GameModeData counts as
     * neither) plus the strength override drives IsExpertMode (>= 2),
     * IsMasterMode (>= 3) and ExtraDamageForGetGoodWorld (>= 4). */
    static const float life_m[3] = { 1.0f, 2.0f, 3.0f };
    static const float dmg_m[3] = { 1.0f, 2.0f, 3.0f };
    static const float money_m[3] = { 1.0f, 2.5f, 2.5f };
    static const float knock_m[3] = { 1.0f, 0.9f, 0.8f };
    int get_good = sim->world.get_good_world ? 1 : 0;
    float strength = scale_strength(sim, mode);
    int difficulty, projectile_npc, expert, master, extra_gg;
    int rc;
    /* GameModeData: expert (1) and master (2) both set IsExpertMode,
     * master alone sets IsMasterMode, journey (3) sets neither
     * (GameModeData.cs 6-48). */
    difficulty = 1 + (mode == 1 || mode == 2) + (mode == 2) + get_good;
    projectile_npc = f->type >= 0 && tr_npc_sets_projectile_npc(f->type);
    expert = strength >= 2.0f || difficulty >= 2;
    master = strength >= 3.0f || difficulty >= 3;
    extra_gg = strength >= 4.0f || difficulty >= 4;
    f->is_expert = expert;

    if (expert)
        expert_tweaks(sim, f);
    /* ScaleStats_ApplyGameMode NPC.cs 11856-11870: num2 = 1 with
     * getGoodWorld outside journey (NPC.cs 11860-11861). Journey's
     * GameModeData multipliers are all 1 (GameModeData.cs 44-48), so the
     * pass is a no-op there. */
    if (mode != 3) {
        if (!projectile_npc) {
            f->value = (float)(int32_t)(f->value * (money_m[mode] + (float)get_good));
            f->life_max = (int32_t)((float)f->life_max * (life_m[mode] + (float)get_good));
        }
        f->damage = (int32_t)((float)f->damage * (dmg_m[mode] + (float)get_good));
        f->kbr *= knock_m[mode];
    }
    if (get_good && extra_gg) {
        /* ExtraDamageForGetGoodWorld. NPC.cs 11714-11715. */
        f->damage += f->damage / 3;
    }
    if (expert) {
        /* GetStatScalingFactors(1): balance 1, boost 0.35 (NPC.cs 12131-12145). */
        rc = multiplayer_stats(sim, f, 1, 1.0f, 0.35f,
                               master ? 0.85f : 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* ScaleStats_UseStrengthMultiplier NPC.cs 11738-11782: a 1f strength
     * returns at once (NPC.cs 11738-11741). */
    if (strength != 1.0f) {
        if (!projectile_npc)
            f->life_max = (int32_t)((float)f->life_max * strength);
        f->damage = (int32_t)((float)f->damage * strength);
        float m2 = 1.0f, m3 = 2.0f, m4 = 3.0f;
        if (get_good) {
            m2 += 1.0f;
            m3 += 1.0f;
            m4 += 1.0f;
        }
        if (!projectile_npc) {
            /* Normal/Expert EnemyMoneyDropMultiplier, +1 getGoodWorld
             * (NPC.cs 11761-11771). */
            float v5 = 1.0f, v6 = 2.5f;
            if (get_good) {
                v5 += 1.0f;
                v6 += 1.0f;
            }
            f->value = (float)(int32_t)(f->value
                * scale_remap_clamped(strength, m2, m3, v5, v6));
        }
        /* Normal/Master KnockbackToEnemiesMultiplier (NPC.cs 11773-11775). */
        f->kbr *= scale_remap_clamped(strength, m2, m4, 1.0f, 0.8f);
    }
    /* strengthMultiplier = num2 (NPC.cs 11731) has no ported reader; the
     * defaults value set in tr_npc_new stands. */
    if ((f->type < 0 || !projectile_npc) && f->life_max < 6)
        f->life_max = 6;
    return TR_TICK_OK;
}

static int apply_live_scale(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.ScaleStats NPC.cs 11690-11733 with the world's GameModeData:
     * normal, expert, master and journey, with and without getGoodWorld.
     * The defaults table is the raw 1x SetDefaults; journey's strength
     * comes from the DifficultySliderPower (CreativePowers.cs 897-915). */
    int mode = identity_game_mode(sim);
    scale_fields_t f;
    int rc;

    if (!(npc->type >= 0 && tr_npc_sets_needs_expert_scaling(npc->type))
        && (npc->life_max <= 5 || npc->damage == 0 || npc->friendly
            || npc->town_npc))
        return TR_TICK_OK;
    /* ScaleStats receives Main.GameModeInfo (Main.cs 2617, NPC.cs 2582,
     * 2652-2653, 11454) and uses NPCStrengthHelper(gameModeData, strength,
     * Main.getGoodWorld) (NPC.cs 11690-11736, NPCStrengthHelper.cs 36-49).
     * Main._overrideForExpertMode only affects Main.expertMode (Main.cs
     * 2661-2674), never Main.GameModeInfo or ScaleStats. */
    if (mode < 0 || mode > 3)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ScaleStats mode=%d NPC.cs 11706",
                                mode);
    if (npc->net_id >= -65 && npc->net_id <= -11
        && (mode >= 1 || (npc->net_id != -14 && npc->net_id != -15))
        && tr_npc_defaults_index(npc->type) >= 0) {
        /* SetDefaultsFromNetId flag false (NPC.cs 1903-2584): ScaleStats ran
         * on the base type inside SetDefaults_ForNetId, then the variant
         * scales defense, damage, life and value by `scale` and
         * knockBackResist by 2 - scale, with no second ScaleStats. */
        float s = npc->scale;

        f.type = npc->type;
        f.life_max = (int32_t)tr_npc_defaults_lifeMax(npc->type);
        f.damage = (int32_t)tr_npc_defaults_damage(npc->type);
        f.defense = (int32_t)tr_npc_defaults_defense(npc->type);
        f.value = tr_npc_defaults_value(npc->type);
        f.kbr = tr_npc_defaults_knockBackResist(npc->type);
        f.scale = s;
        f.boss = tr_npc_defaults_boss(npc->type);
        rc = scale_stats_fields(sim, mode, &f);
        if (rc != TR_TICK_OK)
            return rc;
        if (f.scale != s)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented ScaleStats scale change on net base NPC.cs 11891");
        npc->defense = (int32_t)((float)f.defense * s);
        if (npc->net_id == -14 || npc->net_id == -15) {
            /* NPC.cs 2043-2063. */
            npc->damage = (int32_t)((double)((float)f.damage * s) * 1.1);
            npc->life_max = npc->net_id == -14
                ? (int32_t)((double)((float)f.life_max * s) * 1.1) : 400;
        } else {
            npc->damage = (int32_t)((float)f.damage * s);
            npc->life_max = (int32_t)((float)f.life_max * s);
        }
        npc->value = (float)(int32_t)(f.value * s);
        npc->knock_back_resist = f.kbr * (2.0f - s);
        if (f.is_expert)
            npc->stats_are_scaled_for_this_many_players = 1;
        npc->life = npc->life_max;
        npc->def_damage = npc->damage;
        npc->def_defense = npc->defense;
        return TR_TICK_OK;
    }
    if (mode >= 1
        && (npc->net_id < -10 || (npc->net_id < 0 && tr_npc_defaults_index(npc->type) < 0)))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ScaleStats net variant %d NPC.cs 1903",
                                (int)npc->net_id);
    f.type = npc->type;
    f.life_max = npc->life_max;
    f.damage = npc->damage;
    f.defense = npc->defense;
    f.value = npc->value;
    f.kbr = npc->knock_back_resist;
    if (npc->net_id < 0 && mode >= 1) {
        /* Flag-true variants -1..-10 (NPC.cs 1903-2040, 2577-2581): the base
         * SetDefaults ran ScaleStats first, whose only surviving write is
         * knockBackResist *= knock; the variant then multiplies its own
         * factor and the second ScaleStats below applies knock again. The
         * table holds base * factor from a normal-mode dump. */
        static const float knock_m[3] = { 1.0f, 0.9f, 0.8f };
        int32_t b = npc->type;
        float kb = (float)tr_npc_defaults_knockBackResist(b);
        float factor = 1.0f;
        int has_factor = 1;

        switch (npc->net_id) {
        case -1: case -2: case -3: factor = 1.2f; break;
        case -4: factor = 1.4f; break;
        case -5: factor = 0.95f; break;
        case -7: factor = 0.9f; break;
        default: has_factor = 0; break;
        }
        if (!(tr_npc_sets_needs_expert_scaling(b))
            && (tr_npc_defaults_lifeMax(b) <= 5 || tr_npc_defaults_damage(b) == 0
                || tr_npc_defaults_friendly(b) || tr_npc_defaults_townNPC(b))) {
            /* The base ScaleStats returned early. */
        } else if (mode == 3) {
            /* Journey: ApplyGameMode is a no-op (GameModeData.cs 44-48) and
             * the base strength comes from ScaleStats_UseStrengthMultiplier's
             * KnockbackToEnemiesMultiplier remap (NPC.cs 11773-11775). */
            float strength = scale_strength(sim, mode);
            float m2 = 1.0f, m3 = 2.0f, m4 = 3.0f;

            if (sim->world.get_good_world) {
                m2 += 1.0f;
                m3 += 1.0f;
                m4 += 1.0f;
            }
            if (strength != 1.0f)
                kb *= scale_remap_clamped(strength, m2, m4, 1.0f, 0.8f);
        } else {
            kb *= knock_m[mode];
        }
        if (has_factor)
            kb *= factor;
        f.kbr = kb;
    }
    f.scale = npc->scale;
    f.boss = npc->boss;
    rc = scale_stats_fields(sim, mode, &f);
    if (rc != TR_TICK_OK)
        return rc;
    npc->life_max = f.life_max;
    npc->damage = f.damage;
    npc->defense = f.defense;
    npc->value = f.value;
    npc->knock_back_resist = f.kbr;
    npc->scale = f.scale;
    if (f.is_expert)
        npc->stats_are_scaled_for_this_many_players = 1;
    npc->life = npc->life_max;
    npc->def_damage = npc->damage;
    npc->def_defense = npc->defense;
    return TR_TICK_OK;
}

float tr_npc_enemy_damage_multiplier(const tr_tick_sim_t *sim)
{
    /* Main.GameModeInfo.EnemyDamageMultiplier (GameModeData.cs 9-48):
     * normal 1, expert 2, master 3, journey 1. */
    static const float m[4] = { 1.0f, 2.0f, 3.0f, 1.0f };
    int mode = identity_game_mode(sim);

    return (mode >= 0 && mode <= 3) ? m[mode] : 1.0f;
}

int tr_npc_expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673: the override, getGoodWorld, then
     * the game mode (expert 1, master 2). */
    int mode;

    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    mode = identity_game_mode(sim);
    return mode == 1 || mode == 2;
}

int tr_npc_master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode. Main.cs 2644-2656: the override, getGoodWorld in an
     * expert-mode world, then the game mode (master 2). */
    int mode;

    if (sim->world.override_for_master_mode)
        return 1;
    mode = identity_game_mode(sim);
    if (sim->world.get_good_world && (mode == 1 || mode == 2))
        return 1;
    return mode == 2;
}

float tr_npc_town_damage_multiplier(const tr_tick_sim_t *sim)
{
    /* Main.GameModeInfo.TownNPCDamageMultiplier (GameModeData.cs 12-46):
     * normal 1, expert 1.5, master 1.75, journey 2. */
    static const float m[4] = { 1.0f, 1.5f, 1.75f, 2.0f };
    int mode = identity_game_mode(sim);

    return (mode >= 0 && mode <= 3) ? m[mode] : 1.0f;
}

float tr_npc_knockback_to_enemies_multiplier(const tr_tick_sim_t *sim)
{
    /* Main.GameModeInfo.KnockbackToEnemiesMultiplier (GameModeData.cs 11-45):
     * normal 1, expert 0.9, master 0.8, journey 1. */
    static const float m[4] = { 1.0f, 0.9f, 0.8f, 1.0f };
    int mode = identity_game_mode(sim);

    return (mode >= 0 && mode <= 3) ? m[mode] : 1.0f;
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
        /* NPC.cs 65255-65261: the Main.rand.Next(3) draws whenever
         * getGoodWorld is on, remap or not. */
        if (tr_rng_next_max(&sim->main_rand, 3, 65255u) != 0) {
            if (type == 46)
                type = 614;
            if (type == 62)
                type = 66;
        }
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
    rc = tr_npc_give_town_unique_data(sim, npc, type);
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
