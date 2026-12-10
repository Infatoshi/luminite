// Worldgen simulation state owned by the registered-pass driver and Reset.
// B3 fills this through tr_worldgen_register_loader. This file is not a
// checkpoint parser.

#ifndef TERRARIA_WORLDGEN_SIM_H
#define TERRARIA_WORLDGEN_SIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "terraria/checkpoint.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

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

enum {
    TR_WG_PASS_RESET = 0,
    TR_WG_PASS_TERRAIN = 1,
    TR_WG_PASS_DUNES = 2,
    TR_WG_PASS_COUNT = 107
};

enum {
    TR_WG_HELL_CHEST_ITEMS = 5,
    TR_WG_STATUE_LIST_MAX = 80,
    TR_WG_TREE_TOPS = 13,
    TR_WG_RNG_CALL_CAP = 1048576,
    TR_WG_PYR_CAP = 32,
    /* GenVars.maxOrePatch is initonly 50. orePatchX is new int[maxOrePatch]. */
    TR_WG_ORE_PATCH_CAP = 50,
    /* GenVars.maxTunnels is initonly 50. tunnelX is new int[maxTunnels]. */
    TR_WG_TUNNEL_CAP = 50,
    /* GenVars.maxLakes is initonly 50. LakeX is new int[maxLakes]. */
    TR_WG_LAKE_CAP = 50,
    /* GenVars.JChestX/Y are new int[100]. There is no named maxJChests. */
    TR_WG_JCHEST_CAP = 100,
    /* GenVars.larvaX/Y are new int[100]. There is no named maxLarva. */
    TR_WG_LARVA_CAP = 100,
    /* GenVars.maxMushroomBiomes is initonly 50.
     * mushroomBiomesPosition is new Point[maxMushroomBiomes]. */
    TR_WG_MUSHROOM_BIOME_CAP = 50,
    /* GenVars.mCaveX/Y are new int[30]. There is no named maxMCaves. */
    TR_WG_MCAVE_CAP = 30,
    /* GenVars.maxOceanCaveTreasure is initonly 2.
     * oceanCaveTreasure is new Point[maxOceanCaveTreasure]. */
    TR_WG_OCEAN_CAVE_TREASURE_CAP = 2,
    /* GenVars.maxDRooms is initonly 100. dRoom* arrays are new T[maxDRooms]. */
    TR_WG_DROOM_CAP = 100,
    /* GenVars.DDoorX/Y/Pos are new int[500]. There is no named maxDDoors. */
    TR_WG_DDOOR_CAP = 500,
    /* GenVars.dungeonPlatformX/Y are new int[500]. */
    TR_WG_DPLATFORM_CAP = 500,
    TR_WG_STRUCT_CAP = 4096,
    TR_WG_TILE_SOLID_MAX = 1024,
    /* Main.liquid = new Liquid[maxLiquid]; Liquid.maxLiquid defaults to 25000. */
    TR_WG_LIQUID_CAP = 25000,
    /* Main.liquidBuffer = new LiquidBuffer[Liquid.maxLiquidBuffer]; 50000. */
    TR_WG_LIQUID_BUFFER_CAP = 50000,
    /* WorldGen.tileCounterMax is 20. tileCounterX/Y are new int[tileCounterMax].
     * tileCounterNext also clips to Main.maxTilesX/Y from identity. */
    TR_WG_TILE_COUNTER_CAP = 20,
    /* WorldGen.trapDiag is new int[4, 2]. */
    TR_WG_TRAP_DIAG_N0 = 4,
    TR_WG_TRAP_DIAG_N1 = 2,
    TR_WG_TRAP_DIAG_LEN = 8,
    /* WorldGen.maxTileCount defaults to 3500. CountedTiles is
     * new Dictionary<Point, bool>(maxTileCount). Spider Caves sets 3500;
     * later gem/cave passes set 300, 1500, or 2500. */
    TR_WG_COUNTED_TILES_CAP = 3500,
    /* Main.npc = new NPC[201]. Main.maxNPCs is 200. NewNPC returns 200 when
     * no slot is free. Bound subset is the NPC.NewNPC writes plus the
     * MakeDungeon homeTileX/Y/homeless stores. */
    TR_WG_NPC_CAP = 201,
    TR_WG_NPC_AI = 4,
    /* BirthdayParty.CelebratingNPCs. Guide tenth adds 4 whoAmI values. */
    TR_WG_CELEBRATING_NPCS_CAP = 16,
    /* Fixed preallocation covers hardened worlds through 8400 by 2400. */
    TR_WG_LOAD_ARENA_BYTES = 1024 * 1024 * 1024,
    TR_WG_HARDENED_MAX_TILES_X = 8400,
    TR_WG_HARDENED_MAX_TILES_Y = 2400,
    /* SurfaceMap.FromArea width = hiveWidth + 10, hiveWidth = 4 * BlockColumnCount,
     * BlockColumnCount = (int)(80 * maxTilesX / 4200). Hardened 8400 => 650. */
    TR_WG20_SURFACE_HEIGHT_CAP = 1024,
    /* ClusterGroup bool[,] / int[,] are BlockColumnCount x BlockRowCount.
     * BlockRowCount max = (int)(2.0 * 170 * scale) = 680 at 8400, including remix. */
    TR_WG20_HIVE_MAP_W_CAP = 256,
    TR_WG20_HIVE_MAP_H_CAP = 1024,
    /* PostPlacementEffect[,] after Hive.Inflate(20, 20): 680 x 1400 at 8400. */
    TR_WG20_POST_W_CAP = 1024,
    TR_WG20_POST_H_CAP = 2048,
    /* ShapeData HashSet<Point16>. ChambersEntrance holds two concurrent sets. */
    TR_WG20_SHAPE_SLOT_CAP = 4,
    TR_WG20_SHAPE_POINT_CAP = 16384
};

typedef struct {
    int16_t x;
    int16_t y;
} tr_point16_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} tr_rect_i32_t;

typedef struct {
    double x;
    double y;
} tr_vec2d_t;

typedef struct {
    int32_t effective_seed;
    /* Main.ActiveWorldFileData.Seed. DesertHive FastRandom uses this field. */
    int32_t worldfile_seed;
    int32_t max_tiles_x;
    int32_t max_tiles_y;
    int32_t game_mode;
    int32_t evil;
    int32_t calendar_year;
    int32_t calendar_month;
    int32_t calendar_day;
    bool dedicated_server;
    bool remix;
    bool drunk;
    bool dont_starve;
    bool tenth_anniversary;
    bool not_the_bees;
    bool for_the_worthy;
    bool no_traps;
    bool zenith;
    bool force_xmas;
    bool force_halloween;
    bool use_reduced_max_liquids;
} tr_worldgen_identity_t;

typedef struct {
    int32_t skip_count;
    int32_t stuck_count;
    int32_t stuck_amount;
    int32_t cycles;
    int32_t cur_max_liquid;
    int32_t num_liquid;
    int32_t max_liquid;
    bool stuck;
    bool quick_fall;
    bool quick_settle;
    int32_t wet_counter;
    int32_t panic_counter;
    bool panic_mode;
    int32_t panic_y;
} tr_liquid_state_t;

/* Main.liquid entry. C# object-layout order is delay, kill, x, y. */
typedef struct {
    int32_t delay;
    int32_t kill;
    int32_t x;
    int32_t y;
} tr_worldgen_liquid_t;

/* Main.liquidBuffer entry. C# object-layout order is x, y. */
typedef struct {
    int32_t x;
    int32_t y;
} tr_worldgen_liquid_buffer_t;

_Static_assert(sizeof(tr_worldgen_liquid_t) == 16, "Main.liquid entry is 4 i32 fields");
_Static_assert(offsetof(tr_worldgen_liquid_t, delay) == 0, "Liquid.delay is first");
_Static_assert(offsetof(tr_worldgen_liquid_t, kill) == 4, "Liquid.kill is second");
_Static_assert(offsetof(tr_worldgen_liquid_t, x) == 8, "Liquid.x is third");
_Static_assert(offsetof(tr_worldgen_liquid_t, y) == 12, "Liquid.y is fourth");
_Static_assert(sizeof(tr_worldgen_liquid_buffer_t) == 8, "Main.liquidBuffer entry is 2 i32 fields");
_Static_assert(offsetof(tr_worldgen_liquid_buffer_t, x) == 0, "LiquidBuffer.x is first");
_Static_assert(offsetof(tr_worldgen_liquid_buffer_t, y) == 4, "LiquidBuffer.y is second");

/* WorldGen.CountedTiles leftover. .NET Dictionary insertion order. */
typedef struct {
    int32_t count;
    int32_t x[TR_WG_COUNTED_TILES_CAP];
    int32_t y[TR_WG_COUNTED_TILES_CAP];
    uint8_t val[TR_WG_COUNTED_TILES_CAP];
} tr_worldgen_counted_tiles_t;

typedef struct {
    uint64_t gen_draw_count;
    uint64_t main_draw_count;
    uint64_t gen_state_digest;
    uint64_t main_state_digest;
    uint64_t gen_transcript_digest;
    uint64_t main_transcript_digest;
    bool valid;
} tr_worldgen_pass_rng_evidence_t;

/* Main.npc bound subset. Names match the tick/NPC checkpoint layout. */
typedef struct tr_worldgen_npc_slot {
    uint8_t active;
    uint8_t wet;
    uint8_t homeless;
    int32_t type;
    int32_t who_am_i;
    int32_t width;
    int32_t height;
    int32_t home_tile_x;
    int32_t home_tile_y;
    int32_t time_left;
    int32_t target;
    float pos_x;
    float pos_y;
    float ai[TR_WG_NPC_AI];
} tr_worldgen_npc_slot_t;

typedef struct tr_worldgen_i32_list {
    int32_t len;
    int32_t items[TR_WG_CELEBRATING_NPCS_CAP];
} tr_worldgen_i32_list_t;

typedef struct tr_worldgen_sim {
    tr_worldgen_identity_t identity;
    tr_world_t *world;

    tr_rng_stream_t gen_rand;
    tr_rng_stream_t main_rand;
    tr_rng_call_t *gen_calls;
    tr_rng_call_t *main_calls;
    bool verify;
    int32_t last_pass_id;

    bool crimson_left;
    int32_t num_ocean_cave_treasure;
    int32_t ocean_cave_treasure_x[TR_WG_OCEAN_CAVE_TREASURE_CAP];
    int32_t ocean_cave_treasure_y[TR_WG_OCEAN_CAVE_TREASURE_CAP];
    bool skip_desert_tile_check;
    bool grow_grass_underground;
    bool gen;
    bool generating_world;
    bool no_tile_actions;
    /* Main.hardMode; the tick copies it in (tick_worldgen.c sync_rng_in). */
    bool main_hard_mode;
    bool main_halloween; /* Main.halloween, copied in like main_hard_mode */
    bool skip_framing_during_gen;
    bool destroy_object;
    /* Main.player[plr].direction for PlaceTile's Place4x2 arm; 0 when the
     * caller did not supply one (the tick wrapper sets it per call). */
    int32_t place_player_direction;
    bool merge_up;
    bool merge_down;
    bool merge_left;
    bool merge_right;
    int32_t small_consecutives_found;
    int32_t small_consecutives_eliminated;
    int32_t tile_counter_num;
    int32_t tile_counter_x[TR_WG_TILE_COUNTER_CAP];
    int32_t tile_counter_y[TR_WG_TILE_COUNTER_CAP];
    int32_t trap_diag[TR_WG_TRAP_DIAG_N0][TR_WG_TRAP_DIAG_N1];

    /* WorldGen.countTiles leftovers. WorldGen.cs 4943-5018. */
    tr_worldgen_counted_tiles_t counted_tiles;
    int32_t num_tile_count;
    int32_t max_tile_count;
    int32_t shroom_count;
    int32_t lava_count;
    int32_t ice_count;
    int32_t sand_count;
    int32_t rock_count;

    tr_liquid_state_t liquid;
    tr_worldgen_liquid_t *liquids;
    int32_t liquid_cap;
    tr_worldgen_liquid_buffer_t *liquid_buffer;
    int32_t liquid_buffer_cap;
    int32_t num_liquid_buffer;

    int32_t num_clouds;
    float wind_speed_current;
    float wind_speed_target;
    float cloud_alpha;
    float max_raining;
    bool raining;
    int32_t heart_count;
    int32_t heart_pos_x[100];
    int32_t heart_pos_y[100];
    double slime_rain_time;
    float cloud_bg_active;
    int32_t world_id;
    int32_t moon_type;
    bool xmas;
    bool halloween;
    bool tile_solid_659;

    int32_t extra_bast_statue_count;
    int32_t extra_bast_statue_count_max;

    int32_t copper;
    int32_t iron;
    int32_t silver;
    int32_t gold;
    int32_t copper_bar;
    int32_t iron_bar;
    int32_t silver_bar;
    int32_t gold_bar;
    int32_t saved_copper;
    int32_t saved_iron;
    int32_t saved_silver;
    int32_t saved_gold;
    bool crimson;
    uint16_t jungle_hut;

    int32_t num_ore_patch;
    int32_t ore_patch_x[TR_WG_ORE_PATCH_CAP];
    int32_t num_tunnels;
    int32_t *tunnel_x;
    int32_t tunnel_cap;
    int32_t num_lakes;
    int32_t *lake_x;
    int32_t lake_cap;
    int32_t num_mushroom_biomes;
    int32_t mushroom_biome_x[50];
    int32_t mushroom_biome_y[50];
    int32_t num_oasis;
    bool mud_wall;
    int32_t hell_chest;
    int32_t jungle_x;
    int32_t num_mcaves;
    int32_t *m_cave_x;
    int32_t *m_cave_y;
    int32_t m_cave_cap;
    int32_t num_island_houses;
    int32_t sky_island_house_count;
    int32_t floating_island_house_x[30];
    int32_t floating_island_house_y[30];
    int32_t floating_island_style[30];
    bool sky_lake[30];
    int32_t d_enterance_x;
    int32_t num_d_rooms;
    int32_t num_d_doors;
    bool generated_shadow_key;
    int32_t num_dungeon_platforms;
    int32_t num_j_chests;
    int32_t j_chest_x[TR_WG_JCHEST_CAP];
    int32_t j_chest_y[TR_WG_JCHEST_CAP];
    int32_t t_left;
    int32_t t_right;
    int32_t t_top;
    int32_t t_bottom;
    int32_t t_rooms;
    int32_t l_altar_x;
    int32_t l_altar_y;
    int32_t jungle_item_count;
    tr_vec2d_t last_dungeon_hall;
    tr_vec2d_t shimmer_position;
    /* GenVars.dungeonX/Y and Main.dungeonX/Y. Pass 32 writes both. */
    int32_t dungeon_x;
    int32_t dungeon_y;
    int32_t main_dungeon_x;
    int32_t main_dungeon_y;
    int32_t d_min_x;
    int32_t d_max_x;
    int32_t d_min_y;
    int32_t d_max_y;
    int32_t d_room_x[TR_WG_DROOM_CAP];
    int32_t d_room_y[TR_WG_DROOM_CAP];
    int32_t d_room_size[TR_WG_DROOM_CAP];
    int32_t d_room_l[TR_WG_DROOM_CAP];
    int32_t d_room_r[TR_WG_DROOM_CAP];
    int32_t d_room_t[TR_WG_DROOM_CAP];
    int32_t d_room_b[TR_WG_DROOM_CAP];
    bool d_room_treasure[TR_WG_DROOM_CAP];
    int32_t dungeon_platform_x[TR_WG_DPLATFORM_CAP];
    int32_t dungeon_platform_y[TR_WG_DPLATFORM_CAP];
    int32_t d_door_x[TR_WG_DDOOR_CAP];
    int32_t d_door_y[TR_WG_DDOOR_CAP];
    int32_t d_door_pos[TR_WG_DDOOR_CAP];
    uint16_t cracked_type;
    uint16_t moss_tile;
    uint16_t moss_wall;
    uint16_t neon_moss_type;
    int32_t moss_type[3];
    bool dungeon_lake;
    bool d_surface;
    double dx_strength1;
    double dy_strength1;
    double dx_strength2;
    double dy_strength2;

    tr_rect_i32_t underground_desert_location;
    tr_rect_i32_t underground_desert_hive_location;
    int32_t num_larva;
    int32_t larva_x[TR_WG_LARVA_CAP];
    int32_t larva_y[TR_WG_LARVA_CAP];

    int32_t hell_chest_item[TR_WG_HELL_CHEST_ITEMS];
    int32_t hell_chest_item_count;
    tr_point16_t statue_list[TR_WG_STATUE_LIST_MAX];
    int32_t statue_count;

    int32_t beach_borders_width;
    int32_t beach_sand_random_center;
    int32_t beach_sand_random_width_range;
    int32_t beach_sand_dungeon_extra_width;
    int32_t beach_sand_jungle_extra_width;
    int32_t ocean_water_start_random_min;
    int32_t ocean_water_start_random_max;
    int32_t ocean_water_forced_jungle_length;
    int32_t evil_biome_beach_avoidance;
    int32_t evil_biome_avoidance_mid_fixer;
    int32_t lakes_beach_avoidance;
    int32_t small_holes_beach_avoidance;
    int32_t surface_caves_beach_avoidance;
    int32_t surface_caves_beach_avoidance2;
    int32_t left_beach_end;
    int32_t right_beach_start;
    int32_t jungle_origin_x;
    int32_t jungle_min_x;
    int32_t jungle_max_x;
    int32_t snow_origin_left;
    int32_t snow_origin_right;
    int32_t snow_top;
    int32_t snow_bottom;
    int32_t *snow_min_x;
    int32_t snow_min_x_len;
    int32_t *snow_max_x;
    int32_t snow_max_x_len;
    int32_t dungeon_side;
    int32_t dungeon_location;
    int32_t sky_lakes;
    int32_t log_x;
    int32_t log_y;
    int32_t desert_hive_high;
    int32_t desert_hive_low;
    int32_t desert_hive_left;
    int32_t desert_hive_right;
    int32_t shell_start_x_left;
    int32_t shell_start_y_left;
    int32_t shell_start_x_right;
    int32_t shell_start_y_right;
    int32_t num_pyr;

    int32_t tree_bg1;
    int32_t tree_bg2;
    int32_t tree_bg3;
    int32_t tree_bg4;
    int32_t corrupt_bg;
    int32_t jungle_bg;
    int32_t snow_bg;
    int32_t hallow_bg;
    int32_t crimson_bg;
    int32_t desert_bg;
    int32_t ocean_bg;
    int32_t mushroom_bg;
    int32_t underworld_bg;

    int32_t tree_mnt_bg_set1[2];
    int32_t tree_mnt_bg_set2[2];
    int32_t tree_mnt_bg_set3[2];
    int32_t tree_mnt_bg_set4[2];
    int32_t tree_bg_set1[3];
    int32_t tree_bg_set2[3];
    int32_t tree_bg_set3[3];
    int32_t tree_bg_set4[3];
    int32_t main_corrupt_bg[3];
    int32_t main_jungle_bg[3];
    int32_t snow_mnt_bg[2];
    int32_t main_snow_bg[3];
    int32_t main_hallow_bg[3];
    int32_t main_crimson_bg[3];
    int32_t main_desert_bg[3];
    int32_t main_mushroom_bg[3];
    int32_t main_ocean_bg;
    int32_t main_underworld_bg[5];

    int32_t tree_x[4];
    int32_t tree_style[4];
    int32_t cave_back_x[4];
    int32_t cave_back_style[4];
    int32_t ice_back_style;
    int32_t hell_back_style;
    int32_t jungle_back_style;
    int32_t tree_tops[TR_WG_TREE_TOPS];

    double main_world_surface;
    double main_rock_layer;
    double gen_world_surface;
    double gen_world_surface_low;
    double gen_world_surface_high;
    double gen_rock_layer;
    double gen_rock_layer_low;
    double gen_rock_layer_high;
    int32_t water_line;
    int32_t lava_line;
    int32_t gen_rand_seed;
    int32_t last_seed;
    int32_t spawn_tile_x;
    int32_t spawn_tile_y;

    int32_t *pyr_x;
    int32_t *pyr_y;
    int32_t pyr_len;
    int32_t pyr_cap;

    uint8_t *tile_solid;
    int32_t tile_solid_len;
    uint8_t *tile_solid_top;
    int32_t tile_solid_top_len;

    tr_rect_i32_t *structures;
    int32_t structure_count;
    int32_t structure_cap;
    tr_rect_i32_t *protected_structures;
    int32_t protected_structure_count;
    int32_t protected_structure_cap;

    tr_worldgen_pass_rng_evidence_t pass_rng[3];

    tr_world_t owned_world;
    int world_owned;

    int has_checkpoint;
    tr_checkpoint_t checkpoint;
    void *load_arena_mem;
    size_t load_arena_bytes;
    tr_ck_arena_t load_arena;

    /* Pass-20 Full Desert scratch. Heap storage is filled in sim_init and
     * released in sim_free. Pass execution only uses the checked helpers. */
    int16_t *desert_surface_heights;
    int32_t desert_surface_cap;
    int32_t desert_surface_len;
    int32_t desert_surface_x;
    uint8_t *desert_hive_blocks;
    int32_t *desert_hive_clusters;
    int32_t desert_hive_w;
    int32_t desert_hive_h;
    int32_t desert_hive_w_cap;
    int32_t desert_hive_h_cap;
    uint8_t *desert_post_effects;
    int32_t desert_post_w;
    int32_t desert_post_h;
    int32_t desert_post_w_cap;
    int32_t desert_post_h_cap;
    tr_point16_t *desert_shape_points;
    int32_t desert_shape_count[TR_WG20_SHAPE_SLOT_CAP];
    int32_t desert_shape_point_cap;
    int32_t desert_shape_slot_cap;

    /* Pass-24 Granite scratch. Heap storage is filled in sim_init and
     * released in sim_free. Pass execution only uses these cells. */
    struct tr_worldgen_granite_workspace *granite;

    /* Pass-31 Lakes scratch. Heap storage is filled in sim_init and
     * released in sim_free. lake_x aliases lakes->lake_x for schema bind. */
    struct tr_worldgen_lakes_workspace *lakes;

    /* Main.chest. Heap storage is filled in sim_init and released in sim_free.
     * Pass execution only uses these slots. Chest.maxItems is 40. Bound subset
     * is occupied, x, y, and item[40] type/stack/prefix. */
    struct tr_worldgen_buried_chest_workspace *chests;

    /* Main.npc. Bound subset is NPC.NewNPC writes plus MakeDungeon
     * homeless / homeTileX / homeTileY. Checkpoint objects are never null. */
    tr_worldgen_npc_slot_t npcs[TR_WG_NPC_CAP];

    /* BirthdayParty.CelebratingNPCs / GenuineParty. WorldGen.cs 12090-12135. */
    tr_worldgen_i32_list_t celebrating_npcs;
    bool genuine_party;

    /* Pass-32 Dungeon WallDungeon flood. Heap storage is filled in sim_init
     * and released in sim_free. Pass execution only uses these cells. */
    struct tr_worldgen_dungeon_workspace *dungeon;

    /* Tick bind: Main.tileLavaDeath / tileWaterDeath. Worldgen leaves NULL. */
    uint8_t *tile_lava_death;
    int32_t tile_lava_death_len;
    uint8_t *tile_water_death;
    int32_t tile_water_death_len;
} tr_worldgen_sim_t;

_Static_assert(TR_WG_TILE_COUNTER_CAP == 20,
               "WorldGen.tileCounterMax is 20");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).tile_counter_x)
                   == (size_t)TR_WG_TILE_COUNTER_CAP * sizeof(int32_t),
               "tileCounterX visit workspace is tileCounterMax ints");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).tile_counter_y)
                   == (size_t)TR_WG_TILE_COUNTER_CAP * sizeof(int32_t),
               "tileCounterY visit workspace is tileCounterMax ints");
_Static_assert(TR_WG_TRAP_DIAG_N0 == 4 && TR_WG_TRAP_DIAG_N1 == 2
                   && TR_WG_TRAP_DIAG_LEN == 8,
               "WorldGen.trapDiag is int[4,2]");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).trap_diag)
                   == (size_t)TR_WG_TRAP_DIAG_LEN * sizeof(int32_t),
               "trapDiag is a fixed 4 by 2 int array");
_Static_assert(TR_WG_COUNTED_TILES_CAP == 3500,
               "WorldGen.CountedTiles cap is maxTileCount 3500");
_Static_assert(TR_WG_NPC_CAP == 201 && TR_WG_NPC_AI == 4,
               "Main.npc length is 201 and NPC.ai is 4");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).npcs)
                   == (size_t)TR_WG_NPC_CAP * sizeof(tr_worldgen_npc_slot_t),
               "Main.npc is a fixed 201-slot array");
_Static_assert(sizeof(((tr_worldgen_npc_slot_t){0}).ai)
                   == (size_t)TR_WG_NPC_AI * sizeof(float),
               "NPC.ai is 4 floats");
_Static_assert(TR_WG_HARDENED_MAX_TILES_X == 8400
                   && TR_WG_HARDENED_MAX_TILES_Y == 2400,
               "hardened world cap is 8400 by 2400");
_Static_assert(TR_WG20_SURFACE_HEIGHT_CAP == 1024, "pass-20 SurfaceMap height cap");
_Static_assert(TR_WG20_HIVE_MAP_W_CAP == 256 && TR_WG20_HIVE_MAP_H_CAP == 1024,
               "pass-20 hive map caps");
_Static_assert(TR_WG20_POST_W_CAP == 1024 && TR_WG20_POST_H_CAP == 2048,
               "pass-20 post-effect caps");
_Static_assert(TR_WG20_SHAPE_SLOT_CAP == 4 && TR_WG20_SHAPE_POINT_CAP == 16384,
               "pass-20 ShapeData scratch caps");
_Static_assert((size_t)TR_WG20_HIVE_MAP_W_CAP * (size_t)TR_WG20_HIVE_MAP_H_CAP
                   / (size_t)TR_WG20_HIVE_MAP_W_CAP == (size_t)TR_WG20_HIVE_MAP_H_CAP,
               "hive map cap product fits size_t");
_Static_assert((size_t)TR_WG20_POST_W_CAP * (size_t)TR_WG20_POST_H_CAP
                   / (size_t)TR_WG20_POST_W_CAP == (size_t)TR_WG20_POST_H_CAP,
               "post-effect cap product fits size_t");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).desert_shape_count)
                   == (size_t)TR_WG20_SHAPE_SLOT_CAP * sizeof(int32_t),
               "ShapeData slot counts are fixed");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_house_x)
                   == 30u * sizeof(int32_t),
               "floatingIslandHouseX is a fixed 30-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_house_y)
                   == 30u * sizeof(int32_t),
               "floatingIslandHouseY is a fixed 30-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_style)
                   == 30u * sizeof(int32_t),
               "floatingIslandStyle is a fixed 30-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).sky_lake) == 30u * sizeof(bool),
               "skyLake is a fixed 30-bool inline array");
_Static_assert(TR_WG_LAKE_CAP == 50, "GenVars.maxLakes is 50");
_Static_assert(TR_WG_JCHEST_CAP == 100, "GenVars.JChestX length is 100");
_Static_assert(TR_WG_LARVA_CAP == 100, "GenVars.larvaX length is 100");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).larva_x)
                   == (size_t)TR_WG_LARVA_CAP * sizeof(int32_t),
               "larvaX is a fixed 100-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).larva_y)
                   == (size_t)TR_WG_LARVA_CAP * sizeof(int32_t),
               "larvaY is a fixed 100-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).j_chest_x)
                   == (size_t)TR_WG_JCHEST_CAP * sizeof(int32_t),
               "JChestX is a fixed 100-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).j_chest_y)
                   == (size_t)TR_WG_JCHEST_CAP * sizeof(int32_t),
               "JChestY is a fixed 100-int inline array");
_Static_assert(TR_WG_MUSHROOM_BIOME_CAP == 50,
               "GenVars.maxMushroomBiomes is 50");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).mushroom_biome_x)
                   == 50u * sizeof(int32_t),
               "mushroomBiomesPosition X is a fixed 50-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).mushroom_biome_y)
                   == 50u * sizeof(int32_t),
               "mushroomBiomesPosition Y is a fixed 50-int inline array");
_Static_assert(TR_WG_OCEAN_CAVE_TREASURE_CAP == 2,
               "GenVars.maxOceanCaveTreasure is 2");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).ocean_cave_treasure_x)
                   == 2u * sizeof(int32_t),
               "oceanCaveTreasure X is a fixed 2-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).ocean_cave_treasure_y)
                   == 2u * sizeof(int32_t),
               "oceanCaveTreasure Y is a fixed 2-int inline array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).heart_pos_x)
                   == 100u * sizeof(int32_t),
               "WorldGen.heartPos X is Point[100]");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).heart_pos_y)
                   == 100u * sizeof(int32_t),
               "WorldGen.heartPos Y is Point[100]");
_Static_assert(offsetof(tr_worldgen_sim_t, heart_pos_y)
                   == offsetof(tr_worldgen_sim_t, heart_pos_x)
                          + 100u * sizeof(int32_t),
               "WorldGen.heartPos X then Y are adjacent");
_Static_assert(TR_WG_ORE_PATCH_CAP == 50, "GenVars.maxOrePatch is 50");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).ore_patch_x)
                   == (size_t)TR_WG_ORE_PATCH_CAP * sizeof(int32_t),
               "orePatchX is a fixed maxOrePatch int array");
_Static_assert(TR_WG_DROOM_CAP == 100, "GenVars.maxDRooms is 100");
_Static_assert(TR_WG_DDOOR_CAP == 500, "GenVars.DDoorX length is 500");
_Static_assert(TR_WG_DPLATFORM_CAP == 500, "GenVars.dungeonPlatformX length is 500");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).d_room_x)
                   == (size_t)TR_WG_DROOM_CAP * sizeof(int32_t),
               "dRoomX is a fixed maxDRooms int array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).d_door_x)
                   == (size_t)TR_WG_DDOOR_CAP * sizeof(int32_t),
               "DDoorX is a fixed 500-int array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).dungeon_platform_x)
                   == (size_t)TR_WG_DPLATFORM_CAP * sizeof(int32_t),
               "dungeonPlatformX is a fixed 500-int array");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).d_room_treasure)
                   == (size_t)TR_WG_DROOM_CAP * sizeof(bool),
               "dRoomTreasure is a fixed maxDRooms bool array");

void tr_worldgen_identity_default(tr_worldgen_identity_t *id);

int  tr_worldgen_sim_init(tr_worldgen_sim_t *sim, const tr_worldgen_identity_t *id);
void tr_worldgen_sim_free(tr_worldgen_sim_t *sim);
void tr_worldgen_sim_attach_world(tr_worldgen_sim_t *sim, tr_world_t *world);

/* Oracle Tunnels: tunnelX[numTunnels] = x; numTunnels++. Overflow if
 * numTunnels >= maxTunnels. The pass body also stops at maxTunnels-1. */
int tr_worldgen_append_tunnel(tr_worldgen_sim_t *sim, int32_t x);
/* Oracle Mount Caves starts with numMCaves = 0. Array slots stay. */
int tr_worldgen_clear_mcaves(tr_worldgen_sim_t *sim);
/* Oracle Mount Caves: mCaveX[n] = x; mCaveY[n] = y; numMCaves++. */
int tr_worldgen_append_mcave(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/* Pass 19 reads WorldGen.notTheBees. This wave supports only the captured
 * standard false branch. True is fail-closed; there is no NotTheBees port. */
static inline int tr_worldgen_require_not_the_bees_false(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->identity.not_the_bees)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/* Oracle tileCounter: tileCounterNum = 0. Array slots stay. */
static inline int tr_worldgen_tile_counter_reset(tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    sim->tile_counter_num = 0;
    return TR_WG_OK;
}

/* Oracle tileCounterNext: tileCounterX/Y[num] = x/y; num++. Overflow if
 * num >= tileCounterMax. World limits come from identity.max_tiles_*. */
static inline int tr_worldgen_tile_counter_visit(tr_worldgen_sim_t *sim,
                                                 int32_t x, int32_t y)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num < 0)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num >= TR_WG_TILE_COUNTER_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->tile_counter_x[sim->tile_counter_num] = x;
    sim->tile_counter_y[sim->tile_counter_num] = y;
    sim->tile_counter_num++;
    return TR_WG_OK;
}

/* Oracle tileCounterKill reads visit slots [0, tileCounterNum). */
static inline int tr_worldgen_tile_counter_kill_at(const tr_worldgen_sim_t *sim,
                                                   int32_t i, int32_t *x,
                                                   int32_t *y)
{
    if (sim == NULL || x == NULL || y == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num < 0)
        return TR_WG_ERR_INVAL;
    if (sim->tile_counter_num > TR_WG_TILE_COUNTER_CAP)
        return TR_WG_ERR_OVERFLOW;
    if (i < 0 || i >= sim->tile_counter_num)
        return TR_WG_ERR_RANGE;
    *x = sim->tile_counter_x[i];
    *y = sim->tile_counter_y[i];
    return TR_WG_OK;
}

/* Prepare-equivalent defaults, including jungleHut = UnifiedRandom(seed).Next(5).
 * Not a checkpoint load. Pass streams stay unseeded for run_range. */
int tr_worldgen_sim_apply_prepare_defaults(tr_worldgen_sim_t *sim);

uint64_t tr_worldgen_reset_fields_digest(const tr_worldgen_sim_t *sim);

typedef int tr_worldgen_load_boundary_fn(tr_worldgen_sim_t *sim, const char *path);
typedef int tr_worldgen_match_boundary_fn(const tr_worldgen_sim_t *sim, const char *path,
                                          FILE *diff);

typedef struct {
    tr_worldgen_load_boundary_fn *load_boundary;
    tr_worldgen_match_boundary_fn *match_boundary;
} tr_worldgen_loader_t;

void tr_worldgen_register_loader(const tr_worldgen_loader_t *loader);
int  tr_worldgen_load_boundary(tr_worldgen_sim_t *sim, const char *path);
int  tr_worldgen_match_boundary(const tr_worldgen_sim_t *sim, const char *path, FILE *diff);
int  tr_worldgen_loader_present(void);
void tr_worldgen_attach_b3_loader(void);

/* Configure mismatch-only JSONL tile samples around one coordinate. */
void tr_worldgen_matcher_set_diff_region(int32_t center_x, int32_t center_y,
                                         int32_t radius, int32_t max_samples,
                                         int enabled);

/* Test the fail-closed field bindings and exact ordered structure matcher.
 * This does not load a checkpoint or run a pass. */
int tr_worldgen_matcher_selftest(FILE *out);

#endif
