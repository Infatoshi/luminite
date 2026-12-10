/* Player.ResetEffects type-B phase player.ResetEffects.
 * Oracle: Player.cs:15515. Dedicated-server netMode 0; SoundEngine is a no-op.
 * Item references, StatModifier/DefenseStat, and TML damageData stay unbound
 * or schema-skipped. ExtraJumpState[] is bound. PlayerLoader hooks are no-ops.
 */

#include "terraria/world/coin_revenge.h"
#include "terraria/world/pressure_plate.h"

/* world-pressure-plates.mk; links without it skip the reset. */
__attribute__((weak)) void tr_world_pplate_sim_reset(tr_tick_sim_t *sim);
#include "terraria/player/player.h"
#include <string.h>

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

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int reset_effects(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.cs:15517 */
    if (p->extra_accessory && (expert_mode(sim) || sim->world.game_menu))
        p->extra_accessory_slots = 1;
    else
        p->extra_accessory_slots = 0;
    /* Player.cs:15522 */
    if (p->shimmering) {
        p->shimmer_transparency += 0.015f;
        if (p->shimmer_transparency > 0.8f)
            p->shimmer_transparency = 0.8f;
    } else if (p->shimmer_transparency > 0.0f) {
        /* SoundEngine.PlaySound returns before RNG on dedServ. SoundEngine.cs:87 */
        if (p->shimmer_transparency == 0.8f && !sim->world.ded_serv) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PlaySound shimmer Player.cs:15529");
        }
        p->shimmer_transparency -= 0.015f;
        if (p->shimmer_transparency < 0.0f)
            p->shimmer_transparency = 0.0f;
    }
    p->shimmering = 0;
    p->fairy_boots = 0;
    p->hellfire_treads = 0;
    p->moon_lord_legs = 0;
    p->flower_boots = 0;
    p->arctic_diving_gear = 0;
    p->no_building = 0;
    p->strong_bees = 0;
    p->ash_wood_bonus = 0;
    p->shroomite_stealth = 0;
    p->acc_watch = 0;
    p->acc_compass = 0;
    p->acc_depth_meter = 0;
    p->acc_diving_helm = 0;
    p->can_float_in_water = 0;
    p->life_regen = 0;
    p->mana_cost = 1.0f;
    p->has_football = 0;
    p->drawing_football = 0;
    p->move_speed = 1.0f;
    p->bone_armor = 0;
    p->honey = 0;
    p->frost_armor = 0;
    p->rocket_boots = 0;
    p->vanity_rocket_boots = 0;
    p->fire_walk = 0;
    p->no_knockback = 0;
    p->jump_boost = 0;
    p->frog_leg_jump_boost = 0;
    p->sky_stone_effects = 0;
    p->no_fall_dmg = 0;
    p->spawn_max = 0;
    p->space_gun = 0;
    p->kill_guide = 0;
    p->kill_clothier = 0;
    p->lava_immune = 0;
    p->gills = 0;
    p->slow_fall = 0;
    p->find_treasure = 0;
    p->biome_sight = 0;
    p->invis = 0;
    p->night_vision = 0;
    p->enemy_spawns = 0;
    p->has_titanium_storm_buff = 0;
    p->thorns = 0.0f;
    p->aggro = 0;
    p->water_walk = 0;
    p->water_walk2 = 0;
    p->detect_creature = 0;
    p->grav_control = 0;
    /* Player.cs:15611 */
    if (p->forced_gravity > 0)
        p->forced_gravity--;
    p->grav_control2 = 0;
    /* PlayerLoader.ModifyMaxStats Player.cs:15617: ResetMaxStatsToVanilla
     * (PlayerLoader.cs 108-112), then no ModPlayer hooks (critters lane). */
    p->stat_life_max = 100 + p->consumed_life_crystals * 20 + p->consumed_life_fruit * 5;
    p->stat_mana_max = 20 + p->consumed_mana_crystals * 20;
    p->stat_life_max2 = p->stat_life_max;
    p->stat_mana_max2 = p->stat_mana_max;
    p->chloro_ammo_cost80 = 0;
    p->huntress_ammo_cost90 = 0;
    p->ammo_cost80 = 0;
    p->ammo_cost75 = 0;
    p->mana_regen_buff = 0;
    p->has_credits_scene_music_box = 0;
    p->cool_whip_buff = 0;
    p->yoraiz0r_eye = 0;
    p->yoraiz0r_darkness = 0;
    p->has_floating_tube = 0;
    p->has_unicorn_horn = 0;
    p->has_angel_halo = 0;
    p->has_rainbow_cursor = 0;
    p->leinfors_hair = 0;
    p->override_fishing_bobber = -1;
    p->suspiciouslooking_tentacle = 0;
    p->crimson_heart = 0;
    p->light_orb = 0;
    p->blue_fairy = 0;
    p->red_fairy = 0;
    p->green_fairy = 0;
    p->wisp = 0;
    p->bunny = 0;
    p->turtle = 0;
    p->eater = 0;
    p->trident = 0;
    p->skeletron = 0;
    p->hornet = 0;
    p->zephyrfish = 0;
    p->tiki = 0;
    p->lizard = 0;
    p->parrot = 0;
    p->sapling = 0;
    p->c_sapling = 0;
    p->truffle = 0;
    p->yoyo_glove = 0;
    p->counter_weight = 0;
    p->string_color = 0;
    p->yoyo_string = 0;
    p->shadow_dodge = 0;
    p->palladium_regen = 0;
    p->chaos_state = 0;
    p->on_hit_dodge = 0;
    p->on_hit_regen = 0;
    p->on_hit_petal = 0;
    p->ice_barrier = 0;
    p->on_hit_titanium_storm = 0;
    p->max_minions = 1;
    p->max_turrets = 1;
    p->ammo_box = 0;
    p->ammo_potion = 0;
    p->penguin = 0;
    p->spore_sac = 0;
    p->shiny_stone = 0;
    p->empress_brooch = 0;
    p->volatile_gelatin = 0;
    p->has_magiluminescence = 0;
    p->shadow_armor = 0;
    /* Player.cs:15695 */
    if (sim->world.dont_starve_world && sim->world.remix_world)
        p->dont_starve_shader = 0;
    else
        p->dont_starve_shader = sim->world.dont_starve_world ? 1 : 0;
    p->eyebrella_cloud = 0;
    p->stardust_monolith_shader = 0;
    p->nebula_monolith_shader = 0;
    p->vortex_monolith_shader = 0;
    p->solar_monolith_shader = 0;
    p->moon_lord_monolith_shader = 0;
    p->blood_moon_monolith_shader = 0;
    p->shimmer_monolith_shader = 0;
    p->dd2_accessory = 0;
    p->magic_lantern = 0;
    p->rabid = 0;
    p->sunflower = 0;
    p->well_fed = 0;
    p->inferno = 0;
    p->mana_magnet = 0;
    p->life_magnet = 0;
    p->treasure_magnet = 0;
    p->chisel_speed = 0;
    p->life_force = 0;
    p->danger_sense = 0;
    p->endurance = 0.0f;
    p->whip_range_multiplier = 1.0f;
    p->calmed = 0;
    p->beetle_orbs = 0;
    p->beetle_buff = 0;
    p->mini_minotaur = 0;
    p->gold_ring = 0;
    p->solar_shields = 0;
    p->going_down_with_grapple = 0;
    p->fishing_skill = 0;
    p->crate_potion = 0;
    p->sonar_potion = 0;
    p->acc_tackle_box = 0;
    p->acc_fishing_bobber = 0;
    p->acc_fishing_line = 0;
    p->acc_lava_fishing = 0;
    p->acc_fish_finder = 0;
    p->acc_weather_radio = 0;
    p->acc_third_eye = 0;
    p->info_acc_mech_show_wires = 0;
    p->acc_jar_of_souls = 0;
    p->acc_calendar = 0;
    p->acc_stopwatch = 0;
    p->acc_ore_finder = 0;
    p->acc_critter_guide = 0;
    p->acc_dream_catcher = 0;
    p->wall_speed = 1.0f;
    p->tile_speed = 1.0f;
    p->auto_paint = 0;
    p->auto_actuator = 0;
    p->pet_flag_king_slime_pet = 0;
    p->pet_flag_eye_of_cthulhu_pet = 0;
    p->pet_flag_eater_of_worlds_pet = 0;
    p->pet_flag_brain_of_cthulhu_pet = 0;
    p->pet_flag_skeletron_pet = 0;
    p->pet_flag_queen_bee_pet = 0;
    p->pet_flag_destroyer_pet = 0;
    p->pet_flag_twins_pet = 0;
    p->pet_flag_skeletron_prime_pet = 0;
    p->pet_flag_plantera_pet = 0;
    p->pet_flag_golem_pet = 0;
    p->pet_flag_duke_fishron_pet = 0;
    p->pet_flag_lunatic_cultist_pet = 0;
    p->pet_flag_moon_lord_pet = 0;
    p->pet_flag_fairy_queen_pet = 0;
    p->pet_flag_pumpking_pet = 0;
    p->pet_flag_everscream_pet = 0;
    p->pet_flag_ice_queen_pet = 0;
    p->pet_flag_martian_pet = 0;
    p->pet_flag_dd2_ogre_pet = 0;
    p->pet_flag_dd2_betsy_pet = 0;
    p->pet_flag_queen_slime_pet = 0;
    p->pet_flag_volt_bunny = 0;
    p->pet_flag_shadow_mimic = 0;
    p->pet_flag_baby_werewolf = 0;
    p->pet_flag_dynamite_kitten = 0;
    p->pet_flag_plantero = 0;
    p->pet_flag_baby_red_panda = 0;
    p->pet_flag_lil_harpy = 0;
    p->pet_flag_fennec_fox = 0;
    p->pet_flag_glittery_butterfly = 0;
    p->pet_flag_baby_imp = 0;
    p->pet_flag_baby_shark = 0;
    p->pet_flag_upbeat_star = 0;
    p->pet_flag_dd2_gato = 0;
    p->pet_flag_dd2_dragon = 0;
    p->pet_flag_dd2_ghost = 0;
    p->pet_flag_bernie_pet = 0;
    p->pet_flag_glommer_pet = 0;
    p->pet_flag_deerclops_pet = 0;
    p->pet_flag_pig_pet = 0;
    p->pet_flag_chester_pet = 0;
    p->pet_flag_junimo_pet = 0;
    p->pet_flag_blue_chicken_pet = 0;
    p->pet_flag_spiffo = 0;
    p->pet_flag_caveling = 0;
    p->pet_flag_dirtiest_block = 0;
    p->companion_cube = 0;
    p->pet_flag_sugar_glider = 0;
    p->baby_face_monster = 0;
    p->mana_sick = 0;
    p->puppy = 0;
    p->grinch = 0;
    p->black_cat = 0;
    p->spider = 0;
    p->squashling = 0;
    p->magic_cuffs = 0;
    p->cold_dash = 0;
    p->desert_dash = 0;
    p->desert_boots = 0;
    p->sail_dash = 0;
    p->cordage = 0;
    p->magic_quiver = 0;
    p->shimmer_immune = 0;
    p->has_molten_quiver = 0;
    p->magma_stone = 0;
    p->has_raisable_shield = 0;
    p->lava_rose = 0;
    p->eye_spring = 0;
    p->snowman = 0;
    p->scope = 0;
    p->panic = 0;
    p->dino = 0;
    p->crystal_leaf = 0;
    p->pygmy = 0;
    p->raven = 0;
    p->slime = 0;
    p->hornet_minion = 0;
    p->imp_minion = 0;
    p->twins_minion = 0;
    p->spider_minion = 0;
    p->pirate_minion = 0;
    p->sharknado_minion = 0;
    p->stardust_minion = 0;
    p->bats_of_light = 0;
    p->baby_bird = 0;
    p->storm_tiger = 0;
    p->flinx_minion = 0;
    p->abigail_minion = 0;
    p->smolstar = 0;
    p->empress_blade = 0;
    p->stardust_guardian = 0;
    p->stardust_dragon = 0;
    p->ufo_minion = 0;
    p->deadly_sphere_minion = 0;
    p->chilled = 0;
    p->tipsy = 0;
    p->dazed = 0;
    p->frozen = 0;
    p->stoned = 0;
    p->webbed = 0;
    p->custom_c_ced = 0;
    p->ichor = 0;
    p->mana_regen_bonus = 0;
    p->mana_regen_delay_bonus = 0.0f;
    p->carpet = 0;
    p->ice_skate = 0;
    p->dash_type = 0;
    p->spiked_boots = 0;
    p->black_belt = 0;
    p->breath_max = 200;
    p->lava_max = 0;
    p->archery = 0;
    p->poisoned = 0;
    p->venom = 0;
    p->blind = 0;
    p->blackout = 0;
    p->on_fire = 0;
    p->dripping = 0;
    p->hungry = 0;
    p->hearty_meal = 0;
    p->starving = 0;
    p->dripping_slime = 0;
    p->dripping_sparkle_slime = 0;
    p->burned = 0;
    p->suffocating = 0;
    p->on_fire2 = 0;
    p->on_fire3 = 0;
    p->on_frost_burn = 0;
    p->on_frost_burn2 = 0;
    p->frost_burn = 0;
    p->no_items = 0;
    p->cursed = 0;
    p->block_range = 0;
    p->pick_speed = 1.0f;
    p->were_wolf = 0;
    p->ruler_grid = 0;
    p->ruler_line = 1;
    p->bleed = 0;
    p->confused = 0;
    p->withered_armor = 0;
    p->withered_weapon = 0;
    p->parry_damage_buff = 0;
    p->slow_ogre_spit = 0;
    p->has_gem_robe = 0;
    p->wings = 0;
    p->wings_logic = 0;
    p->wing_time_max = 0;
    p->broken_armor = 0;
    p->silence = 0;
    p->slow = 0;
    p->gross = 0;
    p->tongued = 0;
    p->kb_glove = 0;
    p->auto_reuse_glove = 0;
    p->melee_scale_glove = 0;
    p->remote_vision_for_drone = 0;
    p->kb_buff = 0;
    p->long_invince = 0;
    p->p_stone = 0;
    p->mana_flower = 0;
    p->crimson_regen = 0;
    p->ghost_heal = 0;
    p->ghost_hurt = 0;
    p->turtle_armor = 0;
    p->turtle_thorns = 0;
    p->cactus_thorns = 0;
    p->spider_armor = 0;
    p->angler_set_spawn_reduction = 0;
    p->love_struck = 0;
    p->stinky = 0;
    p->dryad_ward = 0;
    p->resist_cold = 0;
    p->electrified = 0;
    p->moon_leech = 0;
    p->headcovered = 0;
    p->vortex_debuff = 0;
    p->wind_pushed = 0;
    p->ballista_panic = 0;
    p->vampire_frog = 0;
    p->can_see_invisible_blocks = 0;
    p->set_vortex = 0;
    p->set_nebula = 0;
    p->set_stardust = 0;
    p->set_forbidden = 0;
    p->set_huntress_t3 = 0;
    p->set_squire_t3 = 0;
    p->set_monk_t3 = 0;
    p->set_apprentice_t3 = 0;
    p->set_huntress_t2 = 0;
    p->set_squire_t2 = 0;
    p->set_monk_t2 = 0;
    p->set_apprentice_t2 = 0;
    p->set_forbidden_cooldown_locked = 0;
    p->nebula_level_damage = 0;
    p->nebula_level_life = 0;
    p->nebula_level_mana = 0;
    p->ignore_water = 0;
    p->melee_enchant = 0;
    p->discount_equipped = 0;
    p->has_lucky_coin = 0;
    p->has_luck_lucky_coin = 0;
    p->has_luck_lucky_horseshoe = 0;
    p->block_extra_jumps = 0;
    /* ExtraJumpLoader.ResetEnableFlags ExtraJumpLoader.cs:182 */
    {
        int32_t ji;
        int32_t njump = (int32_t)(sizeof(p->extra_jumps) / sizeof(p->extra_jumps[0]));
        for (ji = 0; ji < njump; ji++) {
            p->extra_jumps[ji].enabled = 0;
            p->extra_jumps[ji].disabled = 0;
        }
    }
    p->defended_by_paladin = 0;
    p->has_paladin_shield = 0;
    p->has_lucy_the_axe = 0;
    p->prevent_all_item_pickups = 0;
    p->dont_hurt_critters = 0;
    p->dont_hurt_nature = 0;
    /* PortableStoolUsage.Reset PortableStoolUsage.cs:11 */
    p->portable_stool_info.has_a_stool = 0;
    p->portable_stool_info.is_in_use = 0;
    p->portable_stool_info.height_boost = 0;
    p->portable_stool_info.visual_y_offset = 0;
    p->portable_stool_info.map_y_offset = 0;
    /* ResizeHitbox Player.cs:23806. HeightOffsetBoost is 0 after stool Reset
     * unless mount.Active, then Mount.HeightBoost (Player.cs:2260). */
    if (p->mount.active && !tr_mount_supported(p->mount.type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ResizeHitbox mount type %d Player.cs:23809",
                                (int)p->mount.type);
    }
    p->position.y += (float)p->height;
    p->height = 42 + tr_mount_height_boost(p);
    p->position.y -= (float)p->height;
    p->auto_jump = 0;
    p->just_jumped = 0;
    p->jump_speed_boost = 0.0f;
    p->extra_fall = 0;
    p->creative_god_mode = 0;
    /* Player.cs:15986 */
    if (p->phantasm_time > 0)
        p->phantasm_time--;
    if (p->brain_of_confusion_dodge_animation_counter > 0)
        p->brain_of_confusion_dodge_animation_counter--;
    if (p->wire_operations_cooldown > 0)
        p->wire_operations_cooldown--;
    /* Player.cs:15995 */
    if (p->release_use_item)
        p->actuation_rod_lock = 0;
    /* Player.cs:15998 */
    {
        int32_t ni;
        int32_t nagg = (int32_t)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0]));
        for (ni = 0; ni < nagg; ni++)
            p->npc_type_no_aggro[ni] = 0;
    }
    /* ResetProjectileCaches Player.cs:9973 */
    p->highest_storm_tiger_gem_original_damage = 0;
    p->highest_abigail_counter_original_damage = 0;
    {
        int32_t pi;
        int32_t np = (int32_t)(sizeof(p->owned_projectile_counts) / sizeof(p->owned_projectile_counts[0]));
        for (pi = 0; pi < np; pi++)
            p->owned_projectile_counts[pi] = 0;
    }
    /* Player.cs:16003. GameModeData.IsJourneyMode is unbound empty layout;
     * standard game_mode 0 is not journey, so the FarPlacementRange block is skipped. */
    if (p->who_am_i == sim->world.my_player && !p->is_display_doll_or_inanimate) {
        p->equipment_based_luck_bonus = 0.0f;
        p->luck_potion = 0;
        sim->world.player_tile_range_x = 5;
        sim->world.player_tile_range_y = 4;
    }
    /* ResetDamageClassData Player.TML.cs:208. damageData is schema-skipped;
     * attack speed lives in sim->player_attack_speed. */
    tr_player_attack_speed_reset(sim, p);
    /* statDefense = DefenseStat.Default; DefenseEffectiveness Player.cs:15552. */
    tr_player_defense_reset(sim, p);
    /* honeyCombItem / starCloakItem / brainOfConfusionItem / boneGloveItem
     * = null (Player.cs:15614, 15825, 15914, 15957). */
    sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->player_star_cloak_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->player_bone_glove_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->player_brain_of_confusion_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0;
    sim->player_equipped_wings[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = 0; /* 15902 */
    tr_player_set_item_ref(sim, p, "honeyCombItem", NULL);
    tr_player_set_item_ref(sim, p, "starCloakItem", NULL);
    tr_player_set_item_ref(sim, p, "boneGloveItem", NULL);
    tr_player_set_item_ref(sim, p, "brainOfConfusionItem", NULL);
    {
        int32_t o;
        for (o = 0; o < 3; o++)
            sim->player_star_cloak_override[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][o] = 0;
    }
    tr_player_set_item_ref(sim, p, "starCloakItem_manaCloakOverrideItem", NULL);
    tr_player_set_item_ref(sim, p, "starCloakItem_starVeilOverrideItem", NULL);
    tr_player_set_item_ref(sim, p, "starCloakItem_beeCloakOverrideItem", NULL);
    tr_player_set_item_ref(sim, p, "equippedWings", NULL);
    /* Mount.CheckMountBuff Mount.cs:4010 (mount.c). */
    if (p->mount.type != -1) {
        int crc = tr_mount_check_buff(sim, p->who_am_i);
        if (crc != TR_TICK_OK)
            return crc;
    }
    /* PlayerLoader.ResetEffects(this); no ModPlayer hooks. */
    /* PlayerLoader.ResetInfoAccessories(this); no ModPlayer hooks. */
    return TR_TICK_OK;
}

int tr_tick_player_reset_effects(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return reset_effects(sim, p);
}

void tr_player_sim_reset(tr_tick_sim_t *sim)
{
    /* Player-lane state outside the checkpoint, cleared by tr_tick_sim_load
     * so a reused sim or a second sim in the same process starts like a
     * fresh one (docs/mutable-statics.tsv). The value pools are per sim
     * (tr_tick_sim_pool ids 40-48), so two live sims do not share them. */
    tr_player_biomes_sim_reset(sim);
    tr_player_chest_sim_reset(sim);
    tr_player_hurt_sim_reset();
    tr_player_item_check_sim_reset();
    tr_player_item_tools_sim_reset(sim);
    tr_player_melee_hit_sim_reset();
    tr_player_tile_object_sim_reset(sim);
    tr_player_lucy_sim_reset(sim);
    tr_world_revenge_sim_reset(sim);
    if (tr_world_pplate_sim_reset)
        tr_world_pplate_sim_reset(sim);
    if (!sim)
        return;
    memset(sim->potion_delay_mult, 0, sizeof(sim->potion_delay_mult));
    memset(sim->potion_delay_old_mult, 0, sizeof(sim->potion_delay_old_mult));
    memset(sim->player_knockback, 0, sizeof(sim->player_knockback));
    memset(sim->player_armor_pen, 0, sizeof(sim->player_armor_pen));
    memset(sim->mount_drill, 0, sizeof(sim->mount_drill));
    memset(sim->mount_specific_flag, 0, sizeof(sim->mount_specific_flag));
}
