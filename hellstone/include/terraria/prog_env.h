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
    TR_PROG_CRITIC_OBS = 32
};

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

/* Returns 0..3 resource sub-bucket within current milestone frontier
 * (mirrors Netherite resource bucketing so empty stations do not crowd
 * out material-ready frontier snapshots). */
int32_t tr_prog_sub_bucket(const tr_tick_sim_t *sim, const tr_prog_state_t *st);

#ifdef __cplusplus
}
#endif

#endif
