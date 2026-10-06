"""Fields of the real tick sim that the GPU arena keeps (gen_slim.py input).

Names are tick_sim_layout.inc member names. Add a field here when ported
code needs it; gen_slim.py takes its C type from the layout. Each block is
owned by one subsystem (comments) so parallel edits do not collide.
"""

CAPS = {"npc": 8, "projectile": 8, "item": 8}

# Per-environment world scalars and small arrays.
WORLD = [
    # core (locomotion, observation, tick loop)
    "max_tiles_x", "max_tiles_y", "world_surface", "time", "day_time",
    "player_jump_speed", "player_default_gravity", "net_mode", "my_player",
    "mouse_x", "mouse_y",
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
]

# Read-only world tables shared by every env (pointer in tg_world_t).
WORLD_SHARED = [
    "tile_solid", "tile_solid_top",
    # npc update
    "npc_frame_count", "slime_rain_npc",
    # time / world / spawn phases
    "wall_dungeon", "tile_dungeon",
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
    "immune_alpha_direction", "hurt_cooldowns", "petal_timer", "shadow_dodge_timer",
    "bone_glove_timer", "crystal_leaf_cooldown",
    "luck", "nearby_active_npcs", "town_npcs", "invis", "calmed", "sunflower",
    "angler_set_spawn_reduction", "enemy_spawns", "scope", "afk_counter",
]

# Player fields whose elements are tr_tick_item_t, stored as slim tg_item_t.
PLAYER_ITEM_ARRAYS = ["inventory"]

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
]

# Arrays stored sparsely: only these indices exist (arena: player 0 and the
# non-player slot 255). Any other index must stay 0; the tick fails closed.
SPARSE = {"npc.immune": [0, 255]}

PROJECTILE = [
    "active", "type", "position", "velocity", "width", "height",
    # combat
]

ITEM = [
    "active", "type", "stack", "position", "velocity", "width", "height",
    # combat, items
]
