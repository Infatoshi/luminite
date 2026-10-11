/* arena_wg.h: the WorldGen state the lifted tile edits read (gen_device.py
 * SIM_LIFT worldgen_tile_core.c / tile_fall.c, with tr_worldgen_sim_t mapped
 * onto tg_wg_t). tick_worldgen.c binds a process-wide worldgen sim to the
 * tick around each PlaceTile; the slim builds one on the stack per call
 * (arena_proj.h tr_tick_place_tile_result) from the same tick fields and
 * copies the random streams and WorldGen statics back the same way.
 * A field the lifted text reads and tg_wg_t lacks is a compile error. */
#ifndef TG_ARENA_WG_H
#define TG_ARENA_WG_H

#ifndef TERRARIA_WORLDGEN_SIM_H
enum {
    TR_WG_OK = 0,
    TR_WG_ERR_INVAL = -1,
    TR_WG_ERR_NO_LOADER = -2,
    TR_WG_ERR_UNIMPLEMENTED = -3,
    TR_WG_ERR_RANGE = -4,
    TR_WG_ERR_NO_MATRIX = -5,
    TR_WG_ERR_OVERFLOW = -6,
    TR_WG_ERR_MISMATCH = -7
};
#endif
#ifndef TERRARIA_WORLDGEN_PASS_015_SUPPORT_H
enum { TR_WG15_OK = 0 };
#endif
#ifndef TR_WG_CS_EXCEPTION
#define TR_WG_CS_EXCEPTION 1 /* terraria/worldgen_pass_015_support.h */
#endif

/* terraria/worldgen_tile_core.h, tile_query.h, worldgen_buried_chest.h. */
enum {
    TR_TILE_CORE_DIRT = 0, TR_TILE_CORE_STONE = 1, TR_TILE_CORE_SAND = 53, TR_TILE_CORE_MUD = 59,
    TR_TILE_CORE_MUSHROOM_GRASS = 70, TR_TILE_CORE_TIGHT = 165, TR_TILE_CORE_LARGE_PILE = 186,
    TR_TILE_CORE_LARGE_PILE2 = 187, TR_TILE_CORE_CLOUD = 189, TR_TILE_CORE_RAIN_CLOUD = 196,
    TR_TILE_CORE_MARBLE = 367, TR_TILE_CORE_GRANITE = 368, TR_TILE_CORE_SANDSTONE = 396,
    TR_TILE_CORE_HARDENED_SAND = 397, TR_TILE_CORE_DESERT_FOSSIL = 404,
    TR_TILE_CORE_ROLLING_CACTUS = 484, TR_TILE_CORE_ANTLION_EGGS = 485
};
#ifndef TR_STATE_FRAME_NUMBER_SHIFT
#define TR_STATE_FRAME_NUMBER_SHIFT 13
#define TR_STATE_FRAME_NUMBER_MASK UINT32_C(0x00006000)
#endif
#ifndef TR_STATE_TILE_COLOR_MASK
#define TR_STATE_TILE_COLOR_MASK UINT32_C(0x000000f8)
#define TR_STATE_TILE_COLOR_SHIFT 3
#endif
#ifndef TERRARIA_TILE_QUERY_H
typedef struct {
    uint8_t color;
    int fullbright;
    int invisible;
} tr_tile_color_cache_t;
#endif
enum { TR_WG_CHEST_CAP = 8000, TR_WG_CHEST_ITEMS = 40 };
#ifndef TERRARIA_WALL_FRAME_H
enum { TR_WALL_ID_COUNT = 347 };
enum { TR_TILE_GLASS = 54 };
#endif
#ifndef TERRARIA_WORLDGEN_TILE_RULES_H
enum { TR_TILE_ID_COUNT = 693 };
#endif
enum { TR_WG_TREE_GROUND_GEM = 1, TR_WG_TREE_GROUND_VANITY = 2, TR_WG_TREE_GROUND_ASH = 3,
       TR_WG_TREE_GROUND_REGULAR = 4 };
#ifndef TR_WORLDGEN_BEACH_DISTANCE_QUERY
#define TR_WORLDGEN_BEACH_DISTANCE_QUERY 380
#endif
#ifndef TR_VIS_TILE_FULLBRIGHT
#define TR_VIS_TILE_FULLBRIGHT UINT8_C(0x04)
#define TR_VIS_WALL_FULLBRIGHT UINT8_C(0x08)
#endif
#ifndef TR_LIQUID_CHECKING
#define TR_LIQUID_SKIP UINT8_C(0x40)
#define TR_LIQUID_CHECKING UINT8_C(0x80)
#endif
/* rng_stream.h draw-transcript scope: no transcript in the slim. */
#ifndef tr_wg_rng_scope
#define tr_wg_rng_scope(name) ((void)0)
#endif
typedef struct {
    int32_t type;
    int32_t stack;
    int32_t prefix;
} tr_worldgen_chest_item_t;
typedef struct {
    int32_t x;
    int32_t y;
    uint8_t occupied;
    tr_worldgen_chest_item_t item[TR_WG_CHEST_ITEMS];
} tr_worldgen_chest_slot_t;
typedef struct {
    tr_worldgen_chest_slot_t chests[TR_WG_CHEST_CAP];
} tg_wg_chests_t;
/* The tick binds no worldgen NPCs (tick_worldgen.c attach zeroes them):
 * one inactive slot stands for the 201. */
#define TR_WG_NPC_CAP 1
typedef struct {
    uint8_t active;
    float pos_x, pos_y;
    int32_t width, height;
} tg_wg_npc_t;

typedef struct {
    int32_t max_tiles_x;
    int32_t max_tiles_y;
    bool dedicated_server;
    bool remix;
    bool drunk;
    bool dont_starve;
    bool tenth_anniversary;
    bool not_the_bees;
    bool for_the_worthy;
    bool zenith;
} tg_wg_identity_t;

typedef struct {
    tg_wg_identity_t identity;
    tr_world_t *world;
    tg_rng_t gen_rand;
    tg_rng_t main_rand;
    bool gen;
    bool generating_world;
    bool no_tile_actions;
    bool skip_framing_during_gen;
    bool destroy_object;
    /* Main.player[plr].direction for PlaceTile's Place4x2 arm (0: none);
     * tr_tick_place_tile_result sets it per call. */
    int32_t place_player_direction;
    bool merge_up;
    bool merge_down;
    bool merge_left;
    bool merge_right;
    bool crimson;
    bool main_halloween;
    bool main_hard_mode;
    double main_world_surface;
    double main_rock_layer;
    const uint8_t *tile_solid;
    int32_t tile_solid_len;
    const uint8_t *tile_solid_top;
    int32_t tile_solid_top_len;
    tg_wg_npc_t npcs[TR_WG_NPC_CAP];
    tg_wg_chests_t *chests; /* NULL: the tick binds no chest workspace */
    tg_sim_t *tick; /* tick_worldgen.c s_tick */
} tg_wg_t;

#endif
