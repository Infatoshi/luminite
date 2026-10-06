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
    # spawn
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
