"""Fields of the real tick sim that the GPU arena keeps (gen_slim.py input).

Names are tick_sim_layout.inc member names. Add a field here when ported
code needs it; gen_slim.py takes its C type from the layout. Each block is
owned by one subsystem (comments) so parallel edits do not collide.
"""

CAPS = {"npc": 16, "projectile": 8, "item": 16}

# Per-environment world scalars and small arrays.
WORLD = [
    # core (locomotion, observation, tick loop)
    "max_tiles_x", "max_tiles_y", "world_surface", "time", "day_time",
    "player_jump_speed", "player_default_gravity", "net_mode", "my_player",
    "mouse_x", "mouse_y",
    # time / world / spawn phases
    # npc update
    # combat, items
]

# Read-only world tables shared by every env (pointer in tg_world_t).
WORLD_SHARED = [
    "tile_solid", "tile_solid_top",
]

PLAYER = [
    # core
    "active", "dead", "position", "velocity", "width", "height", "direction",
    "control_left", "control_right", "control_jump", "control_down",
    "control_use_item", "run_acceleration", "max_run_speed", "run_slowdown",
    "item_animation", "jump", "release_jump", "step_speed", "stat_life",
    "stat_life_max2", "release_use_item", "selected_item", "inventory",
    # combat (item check, grab items)
]

# Player fields whose elements are tr_tick_item_t, stored as slim tg_item_t.
PLAYER_ITEM_ARRAYS = ["inventory"]

NPC = [
    # core (observation)
    "active", "type", "position", "velocity", "width", "height", "life",
    "life_max", "town_npc", "friendly", "catch_item",
    # npc update, slime AI
    # combat
    # spawn
]

PROJECTILE = [
    "active", "type", "position", "velocity", "width", "height",
    # combat
]

ITEM = [
    "active", "type", "stack", "position", "velocity", "width", "height",
    # combat, items
]
