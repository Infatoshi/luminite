"""Fields of the real tick sim that the GPU arena keeps (gen_slim.py input).

Names are tick_sim_layout.inc member names. Add a field here when ported
code needs it; gen_slim.py takes its C type from the layout. Each block is
owned by one subsystem (comments) so parallel edits do not collide.
"""

import os

# Slot caps per build variant (gen_slim.py writes both; a build picks one
# with -DTG_CAPS_KS). The King Slime arena needs room for its minions,
# loot and dust; the old arena keeps the small caps (a 99 KB env is 26%
# slower at 65k envs than a 64 KB one, DEVLOG 2026-10-09).
CAPS_VARIANTS = {
    "base": ({"npc": 16, "projectile": 8, "item": 8}, 384),
    "ks": ({"npc": 32, "projectile": 8, "item": 32}, 1024),
    # The Eater of Worlds arena (-DTG_CAPS_EOW): 67 worm segments, Vile Spit,
    # per-segment loot and death dust.
    "eow": ({"npc": 128, "projectile": 8, "item": 96}, 3072),
}
CAPS, DUST_CAP = CAPS_VARIANTS[os.environ.get("ARENA_CAPS", "base")]

# Per-environment world scalars and small arrays.
WORLD = [
    # core (locomotion, observation, tick loop)
    "max_tiles_x", "max_tiles_y", "world_surface", "time", "day_time",
    "player_jump_speed", "player_default_gravity", "net_mode", "my_player",
    "mouse_x", "mouse_y", "spawn_tile_x",
    # time / world / spawn phases
    "dont_starve_world", "player_jump_height", "map_fullscreen", "npc_free_cake",
    "override_for_expert_mode", "get_good_world", "remix_world", "rock_layer", "screen_position",
    "screen_height", "raining", "sandstorm_happening", "shimmer_alpha", "graveyard_visual_intensity",
    "player_air_light_decay", "player_solid_light_decay", "buff_scan_area_width",
    "buff_scan_area_height", "dd2_event_ongoing", "game_paused", "player_tile_target_x",
    "player_tile_target_y", "game_update_count",
    "npc_no_spawn_cycle", "slime_rain", "invasion_type", "invasion_delay", "invasion_size",
    "invasion_x", "invasion_warn", "npc_s_width", "npc_s_height", "npc_default_spawn_rate",
    "npc_default_max_spawns", "hard_mode", "blood_moon", "pumpkin_moon", "snow_moon", "eclipse",
    "cloud_alpha", "drunk_world", "wof_npc_index", "npc_downed_boss3", "npc_spawn_rate",
    "npc_max_spawns", "npc_spawn_space_x", "npc_spawn_space_y", "npc_spawn_range_x",
    "npc_spawn_range_y", "npc_safe_range_x", "npc_safe_range_y", "wind_speed_target",
    "should_use_windy_day_music", "spawn_tile_x", "npc_stink_bug_chance", "npc_butterfly_chance",
    "npc_gold_critter_chance", "halloween", "x_mas", "birthday_party_genuine_party",
    "birthday_party_manual_party", "npc_downed_goblins", "world_gen_shadow_orb_smashed",
    "tenth_anniversary_world", "npc_saved_bartender", "npc_downed_boss2", "npc_fairy_log",
    "npc_active_time", "npc_tax_collector", "npc_off_set_delay_time",
    "lantern_night_genuine_lanterns", "lantern_night_manual_lanterns", "num_clouds",
    "lady_bug_rain_boost", "desired_world_events_update_rate", "desired_world_tiles_update_rate",
    "day_rate", "game_menu", "slime_rain_time", "rain_time", "max_raining", "old_max_raining",
    "lantern_night_next_night_is_lantern_night", "fast_forward_time_to_dawn",
    "fast_forward_time_to_dusk", "world_event_updates", "cultist_ritual_delay",
    "cultist_ritual_recheck", "npc_moon_lord_countdown", "npc_downed_golem_boss",
    "birthday_party_was_celebrating", "birthday_party_celebrating_npcs",
    "lantern_night_was_lantern_night", "sandstorm_time_left", "sandstorm_severity",
    "sandstorm_intended_severity", "wind_speed_current", "ded_serv",
    "dd2_event_time_left_until_spawning_begins", "credits_roll_event_credits_roll_remaining_time",
    "world_gen_mystic_logs_event", "pylon_system", "slime_warning_time", "npc_travel_npc",
    "npc_lunar_apocalypse_is_up", "world_gen_spawn_hard_boss", "world_gen_spawn_eye",
    "world_gen_gen", "wiring_num_mechs",
    # npc update
    "npc_off_set_delay_time", "multiplayer_npc_smoothing_range", "blood_moon",
    "remix_world", "slime_rain", "slime_rain_npc_slots", "npc_npcs_found_for_check_active",
    "collision_honey", "collision_shimmer", "ded_serv", "game_menu", "game_paused",
    "world_gen_gen", "dust_d_count", "screen_position", "screen_width", "screen_height",
    "npc_active_range_x", "npc_active_range_y", "npc_s_width", "npc_s_height",
    "npc_active_time", "npc_no_spawn_cycle", "wind_speed_target",
    # combat, items
    "ded_serv", "screen_position", "screen_width", "screen_height", "dust_d_count",
    "game_menu", "game_paused", "world_gen_gen", "item_new_item_disabled",
    "tenth_anniversary_world", "halloween", "x_mas", "time_item_slot_cannot_be_reused_for",
    "item_number_of_new_items", "collision_honey", "collision_shimmer",
    "collision_cache_for_conveyor_belts", "left_world", "right_world", "top_world",
    "bottom_world", "wind_physics", "get_good_world", "remix_world", "hard_mode",
    "npc_kill_count", "npc_no_spawn_cycle", "slime_rain", "dd2_event_ongoing",
    "pumpkin_moon", "snow_moon", "invasion_type", "blood_moon", "override_for_expert_mode",
    "player_item_grab_speed", "player_item_grab_speed_max", "npc_downed_boss3",
]

# Full Player.Update: Collision statics.
# Long-distance sign hover (door.c long_distance_sign).
WORLD += ["sign_bubble", "sign_hover", "sign_x", "sign_y"]

WORLD += ["collision_up", "collision_down", "collision_stair", "collision_stair_fall",
          "collision_sloping"]

# Read-only world tables shared by every env (pointer in tg_world_t).
WORLD_SHARED = [
    "tile_solid", "tile_solid_top",
    # npc update
    "npc_frame_count", "slime_rain_npc",
    # time / world / spawn phases
    "wall_dungeon", "tile_dungeon",
    # combat, items (read-only on the arena paths)
    "tile_cut", "item_cached_item_spawns_by_type",
    # full Player.Update (TryBouncingBlocks)
    "tile_bouncy",
    # client use and hold styles (use_style.c)
    "item_staff", "item_claw", "offsets_player_headgear",
]

PLAYER = [
    # core
    "active", "dead", "position", "velocity", "width", "height", "direction",
    "control_left", "control_right", "control_jump", "control_down",
    "control_use_item", "run_acceleration", "max_run_speed", "run_slowdown",
    "item_animation", "jump", "release_jump", "step_speed", "stat_life",
    "stat_life_max2", "release_use_item", "selected_item", "inventory",
    # npc update (TargetClosest, CheckActive)
    "ghost", "aggro", "npc_type_no_aggro", "tank_pet", "nearby_active_npcs",
    # combat (item check, grab items)
    # player / spawn phases
    "max_fall_speed", "gravity", "acc_run_speed", "mount", "held_proj", "portal_physics_time",
    "shimmer_wet", "shimmering", "wet", "honey_wet", "merman", "trident", "lava_wet",
    "vortex_debuff", "quick_grapple_cooldown", "emote_time", "ghost_dmg", "life_steal",
    "portable_stool_info", "tank_pet", "tank_pet_reset", "snow_ball_launcher_interaction_cooldown",
    "environment_buff_immunity_timer", "hair_dye", "ghost", "stoned", "frozen", "misc_counter",
    "inferno_counter", "time_since_last_dash_started",
    "frames_left_eligible_for_deadmans_chest_death_achievement", "titanium_storm_cooldown",
    "star_cloak_cooldown", "time_since_last_immune_get", "stat_mana", "stat_mana_max2",
    "max_regen_delay", "teleport_time", "teleport_style", "who_am_i", "run_sound_delay",
    "attack_cd", "potion_delay", "zone1", "zone2", "zone3", "zone4", "zone5", "behind_back_wall",
    "grave_immediate_time", "has_garden_gnome_nearby", "luck_needs_sync", "shimmer_monolith_shader",
    "grav_dir", "immune", "immune_time", "immune_no_blink", "immune_alpha",
    "immune_alpha_direction", "hurt_cooldowns", "petal_timer", "stealth_timer", "shadow_dodge_timer",
    "bone_glove_timer", "crystal_leaf_cooldown",
    "luck", "nearby_active_npcs", "town_npcs", "invis", "calmed", "sunflower",
    "angler_set_spawn_reduction", "enemy_spawns", "scope", "afk_counter",
    "who_am_i", "frozen", "webbed", "stoned", "channel", "item_animation_max", "mount",
    "portable_stool_info", "reuse_delay", "select_item_on_next_use", "control_torch",
    "mouse_interface", "non_torch", "item_time", "item_time_max", "auto_reuse_glove",
    "auto_reuse_all_weapons", "alt_function_use", "grav_dir", "item_rotation", "no_items",
    "tool_time", "grappling", "pulley", "pulley_dir", "channel_shot_cache", "attack_cd",
    "melee_npc_hit_cooldown", "tile_speed", "wall_speed", "composite_front_arm",
    "composite_back_arm", "item_height", "item_width", "is_petting_animal",
    "just_dropped_an_item", "music_dist", "dont_consume_wand", "full_rotation", "sleeping",
    "gfx_off_y", "hostile", "held_proj", "frost_burn", "magma_stone", "melee_enchant",
    "luck", "last_creature_hit", "parry_damage_buff", "acc_dream_catcher", "has_lucky_coin",
    "ghost_heal", "ghost_hurt", "set_nebula", "beetle_offense", "on_hit_titanium_storm",
    "on_hit_dodge", "on_hit_regen", "stardust_minion", "on_hit_petal", "crystal_leaf",
    "dont_hurt_critters", "kill_guide", "kill_clothier", "prevent_all_item_pickups",
    "gold_ring", "mana_magnet", "life_magnet", "treasure_magnet", "difficulty",
    "void_vault_info", "magic_quiver", "stat_mana", "stat_mana_max2",
]

# Full Player.Update (arena_player_full.h, lifted from player_update_full.c
# and its callees). Most are reset or set every tick; keeping them makes
# parity compare them.
PLAYER += [
    "auto_jump", "beetle_defense", "beetle_orbs", "black_belt", "bleed", "block_extra_jumps",
    "burned", "can_rocket", "creative_god_mode", "crimson_regen", "dazed",
    "defended_by_paladin", "electrified", "empress_brooch", "endurance", "extra_fall",
    "extra_jumps", "fall_start", "fall_start2", "frog_leg_jump_boost", "has_football",
    "hearty_meal", "honey", "is_the_animal_being_pet_small", "jump_boost", "jump_speed_boost",
    "just_jumped", "life_regen", "life_regen_count", "life_regen_time", "long_invince",
    "magic_cuffs", "moon_lord_legs", "move_speed", "nebula_level_life", "no_fall_dmg",
    "no_knockback", "on_fire", "on_fire2", "on_fire3", "on_frost_burn", "on_frost_burn2",
    "palladium_regen", "panic", "poisoned", "rabid", "rocket_delay", "rocket_release",
    "set_solar", "set_squire_t2", "shadow_dodge", "shiny_stone", "sitting", "slide_dir",
    "sliding", "slow_fall", "solar_shields", "soul_drain", "starving", "stealth", "sticky",
    "suffocating", "tongued", "used_aegis_crystal", "venom", "well_fed", "were_wolf",
    "wet_slime", "sleeping", "eye_helper",
]

# Player fields whose elements are tr_tick_item_t, stored as slim tg_item_t.
PLAYER_ITEM_ARRAYS = ["inventory", "last_visualized_selected_item"]

NPC = [
    # core (observation)
    "active", "type", "position", "velocity", "width", "height", "life",
    "life_max", "town_npc", "friendly", "catch_item",
    # npc update, slime AI
    "who_am_i", "ai_style", "ai", "value", "frame", "frame_counter", "rotation",
    "wet", "collide_x", "collide_y", "old_velocity", "direction", "direction_y",
    "target", "old_target", "old_direction", "old_direction_y", "ai_action",
    "target_rect", "confused", "net_update", "boss", "net_offset", "teleport_time",
    "buff_type", "buff_time", "soul_drain", "on_fire", "dryad_ward", "shimmering",
    "life_regen", "life_regen_count", "life_regen_expected_loss_per_second",
    "dont_take_damage", "immortal", "can_display_buffs", "net_shimmer",
    "shimmer_transparency", "sound_delay", "just_hit", "gfx_off_y", "step_speed",
    "catchable_npc_temp_immunity_counter", "extra_value", "immune", "no_gravity",
    "no_tile_collide", "vanilla_gravity", "vanilla_max_fall_speed",
    "gravity_ignores_space", "gravity_ignores_liquid", "shimmer_wet", "honey_wet",
    "lava_wet", "wet_count", "lava_immune", "old_position", "stair_fall",
    "water_movement_speed", "honey_movement_speed", "lava_movement_speed",
    "shimmer_movement_speed", "time_left", "despawn_encouraged", "release_owner",
    "npc_slots", "damage", "dont_take_damage_from_hostiles", "friendly_regen",
    "local_ai", "scale", "sprite_direction", "spawned_from_statue",
    "catchable_npc_originally_friendly",
    # combat
    # spawn (NewNPC / SetDefaults / live scale; arena_world_npcdefs.h sets
    # any other kept field through its member-detecting setters)
    "damage", "def_damage", "defense", "def_defense", "value", "knock_back_resist", "boss",
    "net_id", "who_am_i", "time_left", "target", "ai", "wet",
    "who_am_i", "ai", "ai_style", "defense", "dont_take_damage",
    "dont_take_damage_from_hostiles", "net_offset", "immune", "no_tile_collide",
    "trap_immune", "immortal", "reflects_projectiles", "knock_back_resist",
    "taken_damage_multiplier", "ichor", "betsys_curse", "on_fire2", "real_life",
    "last_interaction", "player_interaction", "just_hit", "no_gravity", "color", "alpha",
    "damage", "value", "extra_value", "midas", "spawned_from_statue", "net_id", "boss",
    "target", "daybreak",
    # spawn
]

# Arrays stored sparsely: only these indices exist (arena: player 0 and the
# non-player slot 255). Any other index must stay 0; the tick fails closed.
SPARSE = {
    "npc.immune": [0, 255],
    "npc.player_interaction": [0],
    "player.npc_type_no_aggro": [],
    "player.melee_npc_hit_cooldown": list(range(CAPS["npc"])),   # by NPC slot
    "projectile.player_immune": [0],
    "projectile.local_npc_immunity": list(range(CAPS["npc"])),  # by NPC slot
    "world.time_item_slot_cannot_be_reused_for": list(range(CAPS["item"])),  # by item slot
    # Only 210 and 211 are read (NPC.cs bee check); other writes are dropped.
    "world.npc_npcs_found_for_check_active": {"idx": [210, 211], "sink": True},
}

PROJECTILE = [
    "active", "type", "position", "velocity", "width", "height",
    # combat
    "direction", "old_direction", "old_position", "old_velocity", "honey_wet", "lava_wet",
    "shimmer_wet", "wet", "wet_count", "who_am_i", "crit", "armor_penetration", "ai",
    "ai_style", "alpha", "damage", "extra_updates", "friendly", "hostile", "gfx_off_y",
    "identity", "ignore_water", "knock_back", "local_ai", "local_npc_hit_cooldown",
    "local_npc_immunity", "max_penetrate", "minion", "minion_slots", "sentry",
    "net_update", "net_update2", "net_spam", "no_enchantment_visuals", "no_enchantments",
    "npc_proj", "num_hits", "num_updates", "original_damage", "owner", "owner_hit_check",
    "owner_hit_check_distance", "penetrate", "player_immune", "proj_u_uid", "rotation",
    "scale", "sound_delay", "sprite_direction", "step_speed",
    "stops_dealing_damage_after_penetrate_hits", "tile_collide", "time_left", "trap",
    "uses_id_static_npc_immunity", "uses_local_npc_immunity", "uses_owner_melee_hit_cd",
    "id_static_npc_hit_cooldown", "applies_immunity_time_on_single_hits", "arrow",
    "reflected", "manual_direction_change",
]

ITEM = [
    "active", "type", "stack", "position", "velocity", "width", "height",
    # combat, items
    "direction", "wet", "wet_count", "lava_wet", "honey_wet", "shimmer_wet", "who_am_i",
    "alpha", "ammo", "not_ammo", "auto_reuse", "axe", "bait", "being_grabbed", "buff_time",
    "buff_type", "channel", "color", "consumable", "create_tile", "create_wall", "crit",
    "damage", "dye", "favorited", "fishing_pole", "hair_dye", "hammer", "heal_life",
    "heal_mana", "hold_style", "instanced", "keep_time", "knock_back", "make_npc", "mana",
    "material", "max_stack", "mount_type", "net_id", "new_and_shiny", "no_grab_delay",
    "no_melee", "own_ignore", "own_time", "paint", "paint_coating", "pick",
    "player_index_the_item_is_reserved_for", "potion", "prefix", "quest_item", "rare",
    "reuse_delay", "scale", "shimmer_time", "shimmered", "shoot", "shoot_speed",
    "shoots_every_use", "shop_custom_price", "tile_boost", "tile_wand",
    "time_left_in_which_the_item_cannot_be_taken_by_enemies", "time_since_item_spawned",
    "time_since_the_item_has_been_reserved_for_someone", "unique_stack", "use_ammo",
    "use_animation", "use_style", "use_time", "armor_penetration", "value",
]

# ---- lifted Player.Update fields (arena_player_full.h) ----
# Fields the lifted hellstone code reads or writes, added from the compiler's
# missing-member list. Most are reset or recomputed every tick; keeping them
# makes parity compare them too.
ITEM += ['no_wet', 'place_style', 'use_turn']
NPC += ['chaseable', 'cold_damage']
PLAYER += ['acc_diving_helm', 'acc_merman', 'arctic_diving_gear', 'armor_body_slot', 'armor_effect_draw_outlines', 'armor_effect_draw_outlines_forbidden', 'armor_effect_draw_shadow', 'armor_effect_draw_shadow_basilisk', 'armor_effect_draw_shadow_eoc_shield', 'armor_effect_draw_shadow_lokis', 'armor_effect_draw_shadow_subtle', 'armor_head_slot', 'armor_leg_slot', 'ash_wood_bonus', 'available_advanced_shadows_count', 'beetle_counter', 'black_listed_tile_coords_for_grappling', 'blackout', 'blind', 'body', 'body_frame', 'body_frame_counter', 'bone_armor', 'bother_with_unaimed_minecart_tracks', 'breath', 'breath_cd', 'breath_max', 'buff_immune', 'buff_time', 'buff_type', 'cactus_thorns', 'can_carpet', 'can_float_in_water', 'carpet', 'carpet_frame', 'carpet_frame_counter', 'carpet_time', 'cart_ramp_time', 'chest', 'chilled', 'coin_luck', 'control_hook', 'control_mount', 'control_quick_heal', 'control_quick_mana', 'control_throw', 'control_up', 'control_use_tile', 'cursor_item_icon_enabled', 'cursor_item_icon_id', 'dash', 'dash_delay', 'dash_time', 'dash_type', 'delay_use_item', 'desert_boots', 'discount_available', 'discount_equipped', 'drawing_football', 'dry_coral_torch', 'eoc_dash', 'eoc_hit', 'equipment_based_luck_bonus', 'fire_walk', 'fishing_skill', 'flap_sound', 'force_merman', 'force_werewolf', 'forced_gravity', 'frost_armor', 'full_rotation_origin', 'gem', 'gem_count', 'gills', 'going_down_with_grapple', 'grap_count', 'grav_control', 'grav_control2', 'happy_fun_torch_time', 'has_lucy_the_axe', 'has_magiluminescence', 'has_paladin_shield', 'has_raisable_shield', 'head', 'hide_merman', 'hide_wolf', 'highest_abigail_counter_original_damage', 'highest_storm_tiger_gem_original_damage', 'ice_skate', 'ignore_water', 'immune_strikes', 'instant_movement_accumulated_this_frame', 'is_controlled_by_film', 'is_display_doll_or_inanimate', 'is_operating_another_entity', 'kb_buff', 'lady_bug_luck_time_left', 'last_added_avanced_shadow', 'last_chest', 'last_tile_range_x', 'last_tile_range_y', 'last_visualized_selected_item', 'lava_immune', 'lava_max', 'lava_rose', 'lava_time', 'left_timer', 'leg_frame', 'leg_frame_counter', 'legs', 'lock_tile_interactions_timer', 'luck_potion', 'lucky_torch_counter', 'mana_regen_count', 'max_turrets', 'max_turrets_old', 'minion_attack_target_npc', 'minion_rest_target_point', 'mount_fishron_special_counter', 'movement_abilities_cache', 'mushroom_delay_time', 'nearby_torch', 'nearby_torches', 'next_torch_luck_check_center', 'no_throw', 'num_minions', 'old_direction', 'old_position', 'on_track', 'on_wrong_ground', 'owned_large_gems', 'owned_projectile_counts', 'p_stone', 'pick_speed', 'portal_physics_flag', 'potion_delay_time', 'powerrun', 'pulley_frame', 'pulley_frame_counter', 'release_down', 'release_hook', 'release_left', 'release_mount', 'release_quick_heal', 'release_quick_mana', 'release_right', 'release_throw', 'release_up', 'release_use_tile', 'resist_cold', 'restoration_delay_time', 'right_timer', 'rocket_boots', 'rocket_delay2', 'rocket_frame', 'rocket_sound_delay', 'rocket_time', 'rocket_time_max', 'rope_count', 'running_on_sand', 'sand_storm_logic_enabled', 'set_vortex', 'shadow_armor', 'shield_parry_cooldown', 'shield_parry_time_left', 'shield_raised', 'shimmer_immune', 'shimmer_unstuck_helper', 'shoe', 'shroomite_stealth', 'sign', 'slippy', 'slippy2', 'sloping', 'slots_minions', 'slow', 'slow_ogre_spit', 'social_ghost', 'social_ignore_light', 'social_shadow_rocket_boots', 'solar_counter', 'solar_dash_consumed_flare', 'solar_dashing', 'spiked_boots', 'stair_fall', 'stardust_guardian', 'sticky_break', 'suffocate_delay', 'swim_time', 'team', 'thorns', 'tile_entity_anchor', 'tile_interact_attempted', 'tile_interaction_happened', 'time_shimmering', 'tipsy', 'torch_god_cooldown', 'torch_luck', 'touched_tiles', 'track_boost', 'trap_debuff_source', 'try_keeping_hovering_down', 'try_keeping_hovering_up', 'turtle_thorns', 'unlocked_biome_torches', 'used_ambrosia', 'used_galaxy_pearl', 'used_gummy_worm', 'vortex_stealth_active', 'was_in_shimmer_zone', 'water_walk', 'water_walk2', 'wears_robe', 'wet_count', 'wind_pushed', 'wing_frame', 'wing_frame_counter', 'wing_time', 'wing_time_max', 'wings', 'wings_logic', 'withered_weapon', 'wolf_acc', 'yoraiz0r_eye']
WORLD += ['camera_x', 'edit_chest', 'edit_sign', 'gore_gore_time', 'has_interactible_object_that_is_not_a_tile', 'hovering_over_an_npc', 'item_mushroom_delay', 'item_potion_delay', 'item_restoration_delay', 'max_dust_to_draw', 'mouse_right_release', 'music_box2', 'npc_brain_of_gravity', 'npc_chat_corner_item', 'npc_chat_text', 'npc_lady_bug_bad_luck_time', 'npc_lady_bug_good_luck_time', 'override_for_master_mode', 'player_flexible_wand_cycle_offset', 'player_tile_range_x', 'player_tile_range_y', 'scene_metrics', 'smart_interact_npc', 'smart_interact_proj', 'smart_interact_showing_genuine', 'smart_interact_x', 'smart_interact_y', 'water_style', 'wiring_running']
PLAYER += ['mana_regen', 'mana_regen_bonus', 'mana_regen_buff', 'mana_regen_delay', 'mana_regen_delay_bonus', 'nebula_level_mana', 'nebula_mana_counter', 'used_arcane_crystal']

# Kept but not compared: string-pool indices (the slim has no string pool).
# world.scene_metrics: the slim keeps only the exported values the tick
# reads; tg_compare checks those (gen_slim.py).
NOCOMPARE = ["world.npc_chat_text", "world.scene_metrics"]
PLAYER += ['abigail_minion', 'acc_calendar', 'acc_compass', 'acc_critter_guide', 'acc_depth_meter', 'acc_fish_finder', 'acc_fishing_bobber', 'acc_fishing_line', 'acc_jar_of_souls', 'acc_lava_fishing', 'acc_ore_finder', 'acc_stopwatch', 'acc_tackle_box', 'acc_third_eye', 'acc_watch', 'acc_weather_radio', 'actuation_rod_lock', 'ammo_box', 'ammo_cost75', 'ammo_cost80', 'ammo_potion', 'archery', 'auto_actuator', 'auto_paint', 'baby_bird', 'baby_face_monster', 'ballista_panic', 'bats_of_light', 'beetle_buff', 'biome_sight', 'black_cat', 'block_range', 'blood_moon_monolith_shader', 'blue_fairy', 'brain_of_confusion_dodge_animation_counter', 'broken_armor', 'bunny', 'c_sapling', 'can_see_invisible_blocks', 'chaos_state', 'chisel_speed', 'chloro_ammo_cost80', 'cold_dash', 'companion_cube', 'confused', 'cool_whip_buff', 'cordage', 'counter_weight', 'crate_potion', 'crimson_heart', 'cursed', 'custom_c_ced', 'danger_sense', 'dd2_accessory', 'deadly_sphere_minion', 'desert_dash', 'detect_creature', 'dino', 'dont_hurt_nature', 'dont_starve_shader', 'dripping', 'dripping_slime', 'dripping_sparkle_slime', 'dryad_ward', 'eater', 'empress_blade', 'extra_accessory', 'extra_accessory_slots', 'eye_spring', 'eyebrella_cloud', 'fairy_boots', 'find_treasure', 'flinx_minion', 'flower_boots', 'green_fairy', 'grinch', 'gross', 'has_angel_halo', 'has_credits_scene_music_box', 'has_floating_tube', 'has_gem_robe', 'has_luck_lucky_coin', 'has_luck_lucky_horseshoe', 'has_molten_quiver', 'has_rainbow_cursor', 'has_titanium_storm_buff', 'has_unicorn_horn', 'headcovered', 'hellfire_treads', 'hornet', 'hornet_minion', 'hungry', 'huntress_ammo_cost90', 'ice_barrier', 'ichor', 'imp_minion', 'inferno', 'info_acc_mech_show_wires', 'kb_glove', 'leinfors_hair', 'life_force', 'light_orb', 'lizard', 'love_struck', 'magic_lantern', 'mana_cost', 'mana_flower', 'mana_sick', 'max_minions', 'melee_scale_glove', 'mini_minotaur', 'moon_leech', 'moon_lord_monolith_shader', 'nebula_level_damage', 'nebula_monolith_shader', 'night_vision', 'no_building', 'override_fishing_bobber', 'parrot', 'penguin', 'pet_flag_baby_imp', 'pet_flag_baby_red_panda', 'pet_flag_baby_shark', 'pet_flag_baby_werewolf', 'pet_flag_bernie_pet', 'pet_flag_blue_chicken_pet', 'pet_flag_brain_of_cthulhu_pet', 'pet_flag_caveling', 'pet_flag_chester_pet', 'pet_flag_dd2_betsy_pet', 'pet_flag_dd2_dragon', 'pet_flag_dd2_gato', 'pet_flag_dd2_ghost', 'pet_flag_dd2_ogre_pet', 'pet_flag_deerclops_pet', 'pet_flag_destroyer_pet', 'pet_flag_dirtiest_block', 'pet_flag_duke_fishron_pet', 'pet_flag_dynamite_kitten', 'pet_flag_eater_of_worlds_pet', 'pet_flag_everscream_pet', 'pet_flag_eye_of_cthulhu_pet', 'pet_flag_fairy_queen_pet', 'pet_flag_fennec_fox', 'pet_flag_glittery_butterfly', 'pet_flag_glommer_pet', 'pet_flag_golem_pet', 'pet_flag_ice_queen_pet', 'pet_flag_junimo_pet', 'pet_flag_king_slime_pet', 'pet_flag_lil_harpy', 'pet_flag_lunatic_cultist_pet', 'pet_flag_martian_pet', 'pet_flag_moon_lord_pet', 'pet_flag_pig_pet', 'pet_flag_plantera_pet', 'pet_flag_plantero', 'pet_flag_pumpking_pet', 'pet_flag_queen_bee_pet', 'pet_flag_queen_slime_pet', 'pet_flag_shadow_mimic', 'pet_flag_skeletron_pet', 'pet_flag_skeletron_prime_pet', 'pet_flag_spiffo', 'pet_flag_sugar_glider', 'pet_flag_twins_pet', 'pet_flag_upbeat_star', 'pet_flag_volt_bunny', 'phantasm_time', 'pirate_minion', 'puppy', 'pygmy', 'raven', 'red_fairy', 'remote_vision_for_drone', 'ruler_grid', 'ruler_line', 'sail_dash', 'sapling', 'set_apprentice_t2', 'set_apprentice_t3', 'set_forbidden', 'set_forbidden_cooldown_locked', 'set_huntress_t2', 'set_huntress_t3', 'set_monk_t2', 'set_monk_t3', 'set_squire_t3', 'set_stardust', 'sharknado_minion', 'shimmer_transparency', 'silence', 'skeletron', 'sky_stone_effects', 'slime', 'smolstar', 'snowman', 'solar_monolith_shader', 'sonar_potion', 'space_gun', 'spawn_max', 'spider', 'spider_armor', 'spider_minion', 'spore_sac', 'squashling', 'stardust_dragon', 'stardust_monolith_shader', 'stat_life_max', 'stat_mana_max', 'stinky', 'storm_tiger', 'string_color', 'strong_bees', 'suspiciouslooking_tentacle', 'tiki', 'truffle', 'turtle', 'turtle_armor', 'twins_minion', 'ufo_minion', 'vampire_frog', 'vanity_rocket_boots', 'volatile_gelatin', 'vortex_monolith_shader', 'whip_range_multiplier', 'wire_operations_cooldown', 'wisp', 'withered_armor', 'yoraiz0r_darkness', 'yoyo_glove', 'yoyo_string', 'zephyrfish']
# 0083 client frame (arena v3): camera, lighting counter, weather, input
# releases (arena_player_gen.inc client_frame.c / client_frame_world.c).
WORLD += ['camera_lerp_timer', 'camera_lerp_time_toggle', 'atmo', 'background_enabled', 'camera_game_pad_lerp', 'camera_lerp', 'current_pan', 'cursor_override', 'disable_intense_visual_effects', 'dust_lava_bubbles', 'dust_sand_storm_count', 'extreme_wind_counter', 'gfx_quality', 'lightning', 'lightning_decay', 'lightning_speed', 'map_delay', 'map_enabled', 'map_max_x', 'map_max_y', 'map_min_x', 'map_min_y', 'mouse_left', 'mouse_left_release', 'mouse_middle', 'mouse_middle_release', 'mouse_right', 'mouse_x_button1', 'mouse_x_button1_release', 'mouse_x_button2', 'mouse_x_button2_release', 'npc_chat_release', 'num_clouds_temp', 'player_block_interaction_with_projectiles', 'prevent_stack_split_reset', 'render', 'render_count', 'render_now', 'reset_clouds', 'screen_last_position', 'setting_use_reduced_max_liquids', 'should_use_storm_music', 'sign_hover', 'snow_dust', 'stack_split', 'thunder_delay', 'thunder_distance', 'update_map', 'weather_counter', 'wind_counter', 'world_gen_drunk_world_gen', 'world_gen_remix_world_gen', 'world_preparation_state']
PLAYER += ['cursor_item_icon_push', 'cursor_item_icon_text', 'last_mouse_interface', 'old_luck_potion', 'item_location']
# The intern of "" into the string pool (not kept, client_frame.c).
NOCOMPARE += ['player.cursor_item_icon_text']
# statelog merge of oracle 0087 (client draw statics) and player-full.
WORLD += ['map_time', 'map_time_max', 'black_fade_in', 'hide_ui', 'npc_saved_angler']
PLAYER += ['consumed_mana_crystals', 'consumed_life_fruit', 'consumed_life_crystals', 'used_aegis_fruit']
NPC += ['strength_multiplier']
# statelog b922b04: strip 0090 mirror (water and background style, glow
# pulse, hourly clock) and armor visuals in PlayerFrame.
WORLD += ['ess_scale', 'ess_dir', 'bg_delay', 'bg_style', 'background_layer_transition_speed',
          'color_of_surface_backgrounds_modified', 'color_of_surface_backgrounds_base',
          'color_of_the_skies', 'global_timer_paused', 'global_time_wrapped_hourly', 'liquid_alpha',
          'tree_x', 'world_gen_tree_bg1', 'world_gen_tree_bg2', 'world_gen_tree_bg3', 'world_gen_tree_bg4']
PLAYER += ['face', 'face_head', 'c_body', 'waist', 'front', 'back', 'handoff', 'c_front', 'tail',
           'shield', 'handon', 'c_tail', 'c_back', 'c_backpack', 'backpack', 'skin_variant']
# SetBackColor (client_frame.c sky_colors): the sky and tile colours.
WORLD += ['eclipse_light', 'tile_color', 'smoothed_mushroom_light_influence', 'moon_phase']
# DoUpdate's colour animation (client_frame.c animate_colors) and the light
# map's tile reads.
WORLD += ['cursor_alpha', 'cursor_color_direction', 'cursor_color', 'mouse_color', 'cursor_scale',
          'mouse_text_color', 'mouse_text_color_change', 'master_color', 'master_color_dir',
          'demon_torch', 'demon_torch_dir', 'martian_light', 'martian_light_dir',
          'disco_r', 'disco_g', 'disco_b', 'sundial_cooldown', 'moondial_cooldown', 'shimmer_darken',
          'cage_frames']

# ---- lifted Projectile.Update / Kill / NewProjectile (arena_proj.h) ----
PROJECTILE += ["old_pos", "old_rot", "old_sprite_direction", "light", "bobber", "no_drop_item",
               "whip_settings", "should_fall_through", "name_override", "misc_text", "minion_pos",
               "frame_counter", "decides_manual_fall_through"]
WORLD += ["projectile_lance_hitbox_bounds", "wind_physics_strength", "projectile_identity"]
# Arrays the arena never reads back: one sink for every index (gen_slim.py).
SINK = ["world.projectile_identity"]
PROJECTILE += ["whip_points_for_collision", "restrike_delay", "originated_from_activable_tile",
               "net_important", "is_a_preview_dummy", "hide", "glow_mask", "frame", "entity_id",
               "counterweight", "cold_damage", "banner_id_to_respond_to"]
WORLD += ["off_screen_range", "npc_unlocked_slime_rainbow_spawn", "logic_check_screen_width"]
# Projectile.miscText is a string pool index; the slim has no string pool.
NOCOMPARE += ["projectile.misc_text"]
# WorldGen statics and world flags the per-call worldgen binding reads
# (arena_proj.h tg_wg_bind).
WORLD += ["world_gen_no_tile_actions", "world_gen_merge_up", "world_gen_merge_down",
          "world_gen_merge_left", "world_gen_merge_right", "world_gen_destroy_object",
          "world_gen_skip_framing_during_gen", "world_gen_generating_world", "world_gen_crimson",
          "zenith_world", "not_the_bees_world"]
# statelog 0091/0092: the per-frame client clocks and new Player.Update reads.
WORLD += ["g_fade", "g_fade_dir", "g_fader", "time_for_visual_effects"]
PLAYER += ["make_strong_bee"]
# statelog 88aa84c
PLAYER += ["fart_kart_cloud_delay", "cart_flip"]
PLAYER += ["projectiles_to_interact_with", "minecart_left", "mana_sick_reduction", "last_boost",
           "cursor_item_icon_reversed"]
WORLD += ["dd2_event_arena_hitbox"]
# WorldGen.KillTile dust / breakability for SlopeTile (pass_015_support.c).
WORLD_SHARED += ["tile_stone", "tile_moss", "tile_alch"]
# King Slime (arena-ks): AI_015 and its death events.
NPC += ["hide"]
WORLD += ["npc_downed_slime_king", "npc_unlocked_slime_blue_spawn",
          "lantern_night_next_night_is_lantern_night"]
# Item.Prefix (prefix.c, lifted) on a dropped King Slime weapon.
ITEM += ["accessory", "vanity", "current_use_animation_compensation"]
WORLD += ["npc_downed_plant_boss"]
WORLD += ["ignore_errors"]
# statelog e6b68da8 (strip 0104 SmartInteract / hasFocus, the client frame's
# MoonlordDeathDrama.Update, item frame / weapons rack hover).
WORLD += ["has_focus", "smart_cursor_showing", "smart_cursor_wanted_mouse",
          "smart_interact_potion_of_return", "smart_interact_showing_fake",
          "smart_interact_tile_coords", "smart_interact_tile_coords_selected",
          "tile_entities_te_item_frame_my_entity_id", "tile_entities_te_weapons_rack_my_entity_id",
          "tile_interaction_hx", "tile_interaction_hy", "tile_interaction_lx", "tile_interaction_ly",
          "moonlord_death_drama_pieces", "moonlord_death_drama_explosions",
          "moonlord_death_drama_light_sources", "moonlord_death_drama_requested_light",
          "moonlord_death_drama_whitening"]
# statelog de66f1a3
PLAYER += ["face_flower"]
PLAYER += ["is_performing_pogostick_tricks"]
WORLD_SHARED += ["chest_chest_type_to_icon", "chest_chest_type_to_icon2"]
NPC += ["net_spam"]
WORLD += ["world_gen_spawn_meteor", "eclipse"]
WORLD += ["npc_downed_boss1", "npc_eo_c_killed_today", "npc_wo_f_killed_today", "world_gen_crimson"]
# statelog ece92b93: the Torch God event in Player.Update (player_update_full.c).
PLAYER += ["torch_fun_timer", "number_of_torch_attacks_made", "unlit_torch_x", "unlit_torch_y"]
WORLD += ["player_max_torch_attacks"]
PLAYER += ["builder_acc_status", "unlocked_biome_torches"]
# statelog da9d9312
PLAYER += ["eye_color", "shadow_direction", "under_shirt_color"]
# The night surface (demon eyes, zombies; arena-eoc with natural spawns).
NPC += ["old_pos"]
WORLD += ["npc_fire_fly_chance", "npc_fire_fly_multiple"]
NPC += ["old_rot"]
NPC += ["home_tile_y"]

# Main.UpdateTime_StartDay (arena step 3, dawn): angler quest swap, party
# cooldown, moon-event and invasion state it reads and writes.
WORLD += ["angler_quest", "angler_quest_finished", "angler_who_finished_today",
          "birthday_party_party_days_on_cooldown", "check_for_spawns",
          "force_halloween_for_today", "force_x_mas_for_today", "npc_downed_mech_boss_any",
          "npc_downed_pirates", "npc_downed_queen_bee", "npc_total_invasion_points",
          "npc_wave_kills", "npc_wave_number", "world_gen_altar_count",
          "world_gen_num_tree_shakes", "world_gen_prioritized_town_npc_type"]
WORLD_SHARED += ["angler_quest_item_net_ids"]

# statelog 9112e416 (player lane): Player.armor types.
PLAYER += ["armor_type"]

# The rain Deerclops gate in UpdateTime (boss_night_spawn.c).
WORLD += ["npc_downed_deerclops"]

# Main.HandleMeteorFall's sky flag (after the Eater of Worlds' downedBoss2).
WORLD += ["can_show_meteor_fall"]

# statelog 7a41d3b2: NPC.mechQueen, read by a lifted player path.
WORLD += ["npc_mech_queen"]

# statelog 491b4943: Main.moonType, rerolled by a lifted projectile path.
WORLD += ["moon_type"]

# statelog e0d3d3bb: Main.ProjectileUpdateLoopIndex (projectile_update.c).
WORLD += ["projectile_update_loop_index"]

# NPC.SpawnNPC lifted whole (spawn_npc.c, 2026-10-12): the world fields its
# tables read.
WORLD += ["invasion_size_start", "npc_unlocked_slime_yellow_spawn",
          "npc_unlocked_slime_purple_spawn", "npc_unlocked_slime_old_spawn",
          "npc_saved_wizard", "npc_saved_tax_collector", "npc_saved_stylist",
          "npc_saved_mech", "npc_saved_golfer", "npc_saved_goblin",
          "npc_moon_lord_fighting_distance", "npc_fire_fly_friendly",
          "npc_downed_mech_boss1", "npc_downed_mech_boss2", "npc_downed_mech_boss3",
          "npc_downed_martians", "logic_check_screen_height", "dungeon_y",
          "npc_cavern_monster_type"]
