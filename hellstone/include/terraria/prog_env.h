/*
 * Legal Terraria Progression RL ABI:
 *   - 100% legal discrete+aim action space (TR_PROG_ACT = 6), zero teleports,
 *     zero auto-aim, zero item injection, real Recipe.FindRecipes + CraftItem.
 *   - Legal actor observation (TR_PROG_OBS): 15x21 material-encoded tile grid
 *     at [0..314], player state, 6 local NPCs, 6 local dropped items, 10 hotbar
 *     slots, key material totals, and 10-bit craftable-recipe mask.
 *   - Separate privileged critic observation (TR_PROG_CRITIC_OBS = 32) for
 *     asymmetric actor-critic training.
 *   - One-time milestone tracker and shaped reward (tr_prog_reward).
 *
 * Tile grid codes (one discrete value per class, TR_PROG_TILE_*):
 *   0.00 air, 0.08 non-solid foliage/torch, 0.15 soft solid (dirt, grass,
 *   clay, mud, sand, wood block), 0.25 platform, 0.35 stone, 0.45 tree trunk,
 *   0.55 chest/life crystal/altar, 0.65 metal ore (8 pre-hardmode), 0.75 work
 *   bench, 0.85 furnace, 0.95 anvil, 1.00 other solid / out of world,
 *   -0.40 water/honey/shimmer, -0.80 lava.
 *
 * Aim head (act[3], 16 values): a feet-anchored tile offset (dx, dy) from
 * (px, floor_y), px = floor(center_x / 16), floor_y = floor(feet_y / 16), the
 * tile row the player stands on. dy = -1 is the empty tile resting on the
 * floor. See TR_PROG_AIM_DX/DY in prog_env.c and tr_prog_aim_offset().
 *
 * Hotbar category (obs, 10 x 2): 0.1 weapon, 0.2 pickaxe, 0.3 axe, 0.4 wood,
 * 0.5 stone, 0.6 dirt, 0.7 torch, 0.8 work bench, 0.9 furnace, 0.95 anvil,
 * 1.0 other. Stations and tools that land in the backpack (crafted with a
 * full hotbar, or picked back up) are swapped onto hotbar slots 3..9.
 *
 * Critic layout (32): [0..5] tree/stone/ore (dx, dy)/100 (0,0 = none),
 * [6] work bench dist/100 (1.5 none), [7] furnace dist/100 (1.5 none),
 * [8] hostiles/10, [9] time left, [10] life, [11] milestones/20,
 * [12..31] the 20 milestone bits.
 */
#ifndef TERRARIA_PROG_ENV_H
#define TERRARIA_PROG_ENV_H

#include <stdint.h>

#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TR_PROG_ACT = 6,
    TR_PROG_GRID_W = 21,
    TR_PROG_GRID_H = 15,
    TR_PROG_GRID_CELLS = TR_PROG_GRID_W * TR_PROG_GRID_H, /* 315 */
    TR_PROG_PLAYER_STATE = 13,
    TR_PROG_NPCS = 6,
    TR_PROG_NPC_FEAT = 5,
    TR_PROG_ITEMS = 6,
    TR_PROG_ITEM_FEAT = 3,
    TR_PROG_HOTBAR = 10,
    TR_PROG_HOTBAR_FEAT = 2,
    TR_PROG_MAT_TOTALS = 9,
    TR_PROG_CRAFT_COUNT = 10,
    TR_PROG_OBS = TR_PROG_GRID_CELLS
        + TR_PROG_PLAYER_STATE
        + TR_PROG_NPCS * TR_PROG_NPC_FEAT
        + TR_PROG_ITEMS * TR_PROG_ITEM_FEAT
        + TR_PROG_HOTBAR * TR_PROG_HOTBAR_FEAT
        + TR_PROG_MAT_TOTALS
        + TR_PROG_CRAFT_COUNT, /* 415 */
    TR_PROG_CRITIC_OBS = 32,
    TR_PROG_AIM_COUNT = 16,
    TR_PROG_NEAR_KINDS = 5
};

/* Tile grid codes written by tr_prog_observe_actor into obs[0..314]. */
#define TR_PROG_TILE_AIR      0.00f
#define TR_PROG_TILE_FOLIAGE  0.08f
#define TR_PROG_TILE_SOFT     0.15f
#define TR_PROG_TILE_PLATFORM 0.25f
#define TR_PROG_TILE_STONE    0.35f
#define TR_PROG_TILE_TREE     0.45f
#define TR_PROG_TILE_SPECIAL  0.55f
#define TR_PROG_TILE_ORE      0.65f
#define TR_PROG_TILE_BENCH    0.75f
#define TR_PROG_TILE_FURNACE  0.85f
#define TR_PROG_TILE_ANVIL    0.95f
#define TR_PROG_TILE_SOLID    1.00f
#define TR_PROG_TILE_WATER   -0.40f
#define TR_PROG_TILE_LAVA    -0.80f

/* Discrete move / vert / use / aim / craft action values. */
enum {
    TR_PROG_MOVE_NONE = 0,
    TR_PROG_MOVE_LEFT = 1,
    TR_PROG_MOVE_RIGHT = 2
};

enum {
    TR_PROG_VERT_NONE = 0,
    TR_PROG_VERT_JUMP = 1,
    TR_PROG_VERT_DOWN = 2
};

enum {
    TR_PROG_USE_NONE = 0,
    TR_PROG_USE_LEFT = 1,
    TR_PROG_USE_RIGHT = 2
};

enum {
    TR_PROG_CRAFT_NONE = 0,
    TR_PROG_CRAFT_WORKBENCH = 1,   /* Item 36 */
    TR_PROG_CRAFT_TORCH = 2,       /* Item 8 */
    TR_PROG_CRAFT_FURNACE = 3,     /* Item 33 */
    TR_PROG_CRAFT_WOOD_SWORD = 4,  /* Item 24 */
    TR_PROG_CRAFT_WOOD_BOW = 5,    /* Item 39 */
    TR_PROG_CRAFT_WOOD_ARROW = 6,  /* Item 40 */
    TR_PROG_CRAFT_PLATFORM = 7,    /* Item 94 */
    TR_PROG_CRAFT_METAL_BAR = 8,   /* Any pre-hardmode smeltable bar */
    TR_PROG_CRAFT_ANVIL = 9,       /* Iron Anvil 35 / Lead Anvil 716 */
    TR_PROG_CRAFT_METAL_PICK = 10  /* Iron/Lead/Silver/Tungsten/Gold/Platinum Pick */
};

/* 20 one-time progression milestones per episode (never double-counted). */
enum {
    TR_PROG_M_WOOD_1 = 1u << 0,
    TR_PROG_M_WOOD_10 = 1u << 1,
    TR_PROG_M_CRAFT_BENCH = 1u << 2,
    TR_PROG_M_PLACE_BENCH = 1u << 3,
    TR_PROG_M_STONE_20 = 1u << 4,
    TR_PROG_M_MINE_ORE = 1u << 5,
    TR_PROG_M_CRAFT_TORCH = 1u << 6,
    TR_PROG_M_CRAFT_FURNACE = 1u << 7,
    TR_PROG_M_CRAFT_SWORD = 1u << 8,
    TR_PROG_M_KILL_HOSTILE = 1u << 9,
    TR_PROG_M_PLACE_FURNACE = 1u << 10,
    TR_PROG_M_METAL_BAR = 1u << 11,
    TR_PROG_M_CRAFT_ANVIL = 1u << 12,
    TR_PROG_M_PLACE_ANVIL = 1u << 13,
    TR_PROG_M_METAL_PICK = 1u << 14,
    TR_PROG_M_CRAFT_BOW = 1u << 15,
    TR_PROG_M_ARMOR_PIECE = 1u << 16,
    TR_PROG_M_LIFE_CRYSTAL = 1u << 17,
    TR_PROG_M_BOSS_SUMMON = 1u << 18,
    TR_PROG_M_KILL_BOSS = 1u << 19,
    TR_PROG_MILESTONE_COUNT = 20
};

typedef struct {
    uint32_t milestones;
    int32_t ticks;
    int32_t max_ticks;
    int32_t prev_life;
    int32_t prev_wood;
    int32_t prev_stone;
    int32_t prev_ore;
    int32_t kills;
    uint8_t npc_live[TR_TICK_SIM_NPC_CAP];
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    int32_t npc_type[TR_TICK_SIM_NPC_CAP];
    int32_t last_craft_rc;
    int32_t last_craft_item;
    uint32_t subgoals;
    int32_t boss_kills;
    uint8_t npc_boss[TR_TICK_SIM_NPC_CAP];
    int32_t explore_count;
    uint32_t explore_cells[64];
    /* Surface (above world_surface) cells among explore_cells, capped at 16. */
    int32_t explore_surface;
    /* Deepest 4-tile depth bucket below world_surface already rewarded. */
    int32_t depth_buckets;
    /* Recipe-refresh dirty key: inventory + feet tile + AdjTiles box. */
    uint64_t recipe_key;
    int32_t recipe_key_valid;
    /* Critic nearest-tile cache: absolute tile per kind (-1 = none). */
    int32_t near_valid;
    int32_t near_age;
    int32_t near_px;
    int32_t near_py;
    uint32_t near_ms;
    int32_t near_inv;
    int32_t near_x[TR_PROG_NEAR_KINDS];
    int32_t near_y[TR_PROG_NEAR_KINDS];
    /* Crafted station/tool swaps from backpack into hotbar 3..9. */
    int32_t hotbar_swaps;
} tr_prog_state_t;

/* Initialize client-faithful full-mode simulation and progression state. */
int tr_prog_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                  tr_prog_state_t *st, int32_t max_ticks);

/* Advance simulation by one legal tick using act[TR_PROG_ACT]. */
int tr_prog_step(tr_tick_sim_t *sim, tr_prog_state_t *st,
                 const int32_t act[TR_PROG_ACT]);

/* Write 100% legal actor observation (TR_PROG_OBS floats). */
void tr_prog_observe_actor(const tr_tick_sim_t *sim, float obs[TR_PROG_OBS]);

/* Write privileged critic observation (TR_PROG_CRITIC_OBS floats). */
void tr_prog_observe_critic(const tr_tick_sim_t *sim,
                            const tr_prog_state_t *st,
                            float critic_obs[TR_PROG_CRITIC_OBS]);

/* Update one-time milestones and compute step reward. */
float tr_prog_reward(const tr_tick_sim_t *sim, tr_prog_state_t *st,
                     int enable_shaping);

/* Feet-anchored aim table: tile offset (dx, dy) of aim index 0..15 from
 * (px, floor_y). Out-of-range aims clamp to 0..15. */
void tr_prog_aim_offset(int32_t aim, int32_t *dx, int32_t *dy);

/* Returns 0..3 resource sub-bucket within current milestone frontier
 * (mirrors Netherite resource bucketing so empty stations do not crowd
 * out material-ready frontier snapshots). */
int32_t tr_prog_sub_bucket(const tr_tick_sim_t *sim, const tr_prog_state_t *st);

#ifdef __cplusplus
}
#endif

#endif
