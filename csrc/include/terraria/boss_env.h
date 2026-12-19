/*
 * Legal Terraria Boss Gauntlet RL ABI (env_mode 2 candidate).
 *
 *   - Same shapes as prog_env (TR_BOSS_OBS = 415 actor floats with the
 *     15x21 tile grid at [0..314], TR_BOSS_CRITIC_OBS = 32, TR_BOSS_ACT = 6),
 *     so the puffer6-luminite LuminiteEncoder / asymmetric actor-critic /
 *     MinGRU stack runs unchanged.
 *   - 100% legal 6-head action space {3, 3, 2, 16, 4, 3}: move, vertical
 *     (jump / drop through platform), use, 16-direction manual compass aim
 *     (cursor 10 tiles from the player centre, no auto-aim), hotbar slot
 *     0..3, utility (QuickHeal / QuickGrapple keys, the game's own
 *     Player.QuickHeal / Player.QuickGrapple).
 *   - Privileged state (exact boss HP, ai[], off-screen position) only in
 *     the critic observation.
 *   - Scenario preparation (arena, era loadout, time of day) used by
 *     tests/boss_scen.c to build the procedural boss banks, and callable
 *     in-memory by a future mt_env boss mode.
 */
#ifndef TERRARIA_BOSS_ENV_H
#define TERRARIA_BOSS_ENV_H

#include <stdint.h>

#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_sim.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TR_BOSS_ACT = 6,
    TR_BOSS_GRID_W = 21,
    TR_BOSS_GRID_H = 15,
    TR_BOSS_GRID_CELLS = TR_BOSS_GRID_W * TR_BOSS_GRID_H, /* 315 */
    TR_BOSS_PLAYER_STATE = 15,
    TR_BOSS_NPCS = 8,
    TR_BOSS_NPC_FEAT = 6,
    TR_BOSS_PROJS = 6,
    TR_BOSS_PROJ_FEAT = 4,
    TR_BOSS_EXTRA = 13,
    TR_BOSS_OBS = TR_BOSS_GRID_CELLS
        + TR_BOSS_PLAYER_STATE
        + TR_BOSS_NPCS * TR_BOSS_NPC_FEAT
        + TR_BOSS_PROJS * TR_BOSS_PROJ_FEAT
        + TR_BOSS_EXTRA, /* 415 */
    TR_BOSS_CRITIC_OBS = 32
};

/* Offsets into the actor observation. */
enum {
    TR_BOSS_OBS_GRID = 0,
    TR_BOSS_OBS_PLAYER = TR_BOSS_GRID_CELLS,                                   /* 315 */
    TR_BOSS_OBS_NPC = TR_BOSS_OBS_PLAYER + TR_BOSS_PLAYER_STATE,               /* 330 */
    TR_BOSS_OBS_PROJ = TR_BOSS_OBS_NPC + TR_BOSS_NPCS * TR_BOSS_NPC_FEAT,      /* 378 */
    TR_BOSS_OBS_EXTRA = TR_BOSS_OBS_PROJ + TR_BOSS_PROJS * TR_BOSS_PROJ_FEAT   /* 402 */
};

/* Per-head action sizes: {3, 3, 2, 16, 4, 3}. */
#define TR_BOSS_ACT_DIMS {3, 3, 2, 16, 4, 3}

/* Boss-mode info[] slot indices (shared with mt_env.c and nn/env/luminite.h). */
enum {
    TR_BOSS_I_KILL = 10,     /* 1 on the step the boss dies */
    TR_BOSS_I_HP_FRAC = 11,  /* boss life / life_max */
    TR_BOSS_I_DMG = 12,      /* episode damage dealt to the boss */
    TR_BOSS_I_GRAPPLE = 19,  /* episode QuickGrapple uses */
    TR_BOSS_I_HEAL = 20      /* episode QuickHeal uses */
};

enum { TR_BOSS_MOVE_NONE = 0, TR_BOSS_MOVE_LEFT = 1, TR_BOSS_MOVE_RIGHT = 2 };
enum { TR_BOSS_VERT_NONE = 0, TR_BOSS_VERT_JUMP = 1, TR_BOSS_VERT_DOWN = 2 };
enum { TR_BOSS_USE_NONE = 0, TR_BOSS_USE_LEFT = 1 };
enum { TR_BOSS_AIM_DIRS = 16 };      /* 22.5 degree spacing, 0 = +x, 4 = +y (down) */
enum { TR_BOSS_HOTBAR = 4 };
enum { TR_BOSS_UTIL_NONE = 0, TR_BOSS_UTIL_QUICKHEAL = 1, TR_BOSS_UTIL_QUICKGRAPPLE = 2 };

/* Boss NPC types (NPCID). */
enum {
    TR_BOSS_KING_SLIME = 50,
    TR_BOSS_EOC = 4,
    TR_BOSS_EOW = 13,
    TR_BOSS_QUEEN_BEE = 222,
    TR_BOSS_WOF = 113
};

/* tr_boss_setup_ex flags. */
enum {
    TR_BOSS_F_EVAL = 1u << 0,        /* eval_mode 1: hp_pct must be 100 */
    TR_BOSS_F_NO_SPAWN = 1u << 1,    /* do not spawn: the agent uses the summon item */
    TR_BOSS_F_NO_CLIENT = 1u << 2    /* skip tr_client_frame_start (dedicated server tick) */
};

/* Episode outcome. */
enum {
    TR_BOSS_RUNNING = 0,
    TR_BOSS_OUT_KILL = 1,
    TR_BOSS_OUT_DEATH = 2,
    TR_BOSS_OUT_DESPAWN = 3,
    TR_BOSS_OUT_TIMEOUT = 4
};

/* Reward constants (tr_boss_reward). Full kill dense total is
 * TR_BOSS_R_DMG * life_max: 20 for King Slime (2000), 28 for the Eye of
 * Cthulhu (2800), 34 for Queen Bee (3400), so dealing damage dominates the
 * hurt penalty (200 HP lost = -2) and the failure term. */
#define TR_BOSS_R_DMG 0.01f           /* per boss HP removed */
#define TR_BOSS_R_MINION 0.15f        /* per boss-spawned / hostile minion kill */
#define TR_BOSS_R_HURT 0.01f          /* per player HP lost */
#define TR_BOSS_R_KILL 10.0f          /* terminal kill */
#define TR_BOSS_R_KILL_HP 4.0f        /* + this x player hp ratio at the kill */
#define TR_BOSS_R_FAIL 4.0f           /* death, despawn or timeout (subtracted) */

typedef struct {
    int32_t boss_type;
    int32_t flags;
    int32_t hp_pct;
    int32_t ticks;
    int32_t max_ticks;
    int32_t outcome;            /* TR_BOSS_RUNNING or TR_BOSS_OUT_* */
    int32_t boss_seen;          /* a boss part was active at least once */
    int32_t boss_life_max;      /* summed life_max over boss parts at first sight */
    int32_t boss_life_prev;     /* summed boss-part life at the previous reward */
    int32_t dmg_dealt;          /* boss HP removed this episode */
    int32_t dmg_taken;          /* player HP lost this episode */
    int32_t minion_kills;
    int32_t heals;              /* Lesser/Healing potions consumed */
    int32_t grapples;           /* hook projectiles launched */
    int32_t prev_life;
    int32_t prev_potions;
    int32_t prev_act[TR_BOSS_ACT];
    uint8_t downed_before;      /* the boss's downed flag at setup */
    uint8_t npc_live[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_boss[TR_TICK_SIM_NPC_CAP];
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    int32_t npc_type[TR_TICK_SIM_NPC_CAP];
    uint8_t proj_live[TR_TICK_SIM_PROJECTILE_CAP];
} tr_boss_state_t;

/* Scenario facts written by tr_boss_prepare_scenario. */
typedef struct {
    int32_t center_x;           /* arena centre tile column */
    int32_t ground_y;           /* highest ground tile row in the arena */
    int32_t tier1_y;            /* platform rows */
    int32_t tier2_y;
    int32_t x0, x1;             /* arena / bridge column range [x0, x1] */
    int32_t cleared;            /* tiles removed */
    int32_t platforms;          /* platform tiles placed */
    int32_t torches;
    int32_t campfires;
    int32_t blocks;             /* bridge blocks placed (wof) */
    int32_t lava_pit_x0, lava_pit_x1; /* wof doll pit columns, -1 when absent */
    int32_t guide_slot;         /* wof: Guide NPC slot, -1 when absent */
    int32_t npcs_removed;
} tr_boss_arena_t;

/* Names: "king_slime", "eoc", "queen_bee", "eow", "wof". */
int32_t tr_boss_type_from_name(const char *name);
const char *tr_boss_name(int32_t boss_type);
/* The summon item (Slime Crown 560, Suspicious Looking Eye 43, Abeemination
 * 1133, Worm Food 70, Guide Voodoo Doll 267). */
int32_t tr_boss_summon_item(int32_t boss_type);
/* 1 when NPC type t is a part of boss_type (EoW 13..15, WoF 113/114). */
int tr_boss_is_part(int32_t boss_type, int32_t t);
/* The boss's downed flag (NPC.downedSlimeKing, downedBoss1, downedBoss2,
 * downedQueenBee; Main.hardMode for the Wall of Flesh). */
int tr_boss_downed(const tr_tick_sim_t *sim, int32_t boss_type);

/* Scenario building on a loaded worldgen scenario (tests/boss_scen.c):
 * clears and builds the arena (platform tiers, torches, campfire; the wof
 * Underworld bridge with a lava pit for the Guide Voodoo Doll), equips the
 * era loadout through Item.SetDefaults, sets the time of day, removes the
 * template's stray hostile NPCs, spawns the Guide for wof and moves the
 * player onto the arena. bridge_width applies to wof (0: default). The
 * player pool must be decoded and materialized before the call. */
int tr_boss_prepare_scenario(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                             int32_t boss_type, int32_t bridge_width,
                             tr_boss_arena_t *info);

/* Client-faithful full-mode setup (player_update_full 1, arena 0, tile
 * updates frozen, natural spawns off, film quick keys on) and, unless
 * TR_BOSS_F_NO_SPAWN, the boss spawned on tick 0 through
 * NPC.SpawnOnPlayer (NPC.SpawnWOF at the player for the Wall of Flesh),
 * life scaled to hp_pct (training curriculum; TR_BOSS_F_EVAL requires 100). */
int tr_boss_setup_ex(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                     tr_boss_state_t *st, int32_t boss_npc_type,
                     int32_t hp_pct, int32_t max_ticks, uint32_t flags);
int tr_boss_setup(tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                  tr_boss_state_t *st, int32_t boss_npc_type,
                  int32_t hp_pct, int32_t max_ticks);

/* Spawn the boss now (the setup's spawn; exposed for NO_SPAWN tests). */
int tr_boss_spawn(tr_tick_sim_t *sim, tr_boss_state_t *st);

/* Fill the tick action for act[TR_BOSS_ACT] (legal mapping only). */
void tr_boss_build_action(const tr_tick_sim_t *sim, const int32_t act[TR_BOSS_ACT],
                          tr_tick_action_t *ta);

/* One legal tick. Returns the tick rc (TR_TICK_ERR_UNIMPLEMENTED with
 * sim->err naming the C# site on a fail-closed path). */
int tr_boss_step(tr_tick_sim_t *sim, tr_boss_state_t *st, const int32_t act[TR_BOSS_ACT]);

void tr_boss_observe_actor(const tr_tick_sim_t *sim, const tr_boss_state_t *st,
                           float obs[TR_BOSS_OBS]);
void tr_boss_observe_critic(const tr_tick_sim_t *sim, const tr_boss_state_t *st,
                            float critic_obs[TR_BOSS_CRITIC_OBS]);

/* Step reward since the previous call; updates st->outcome. */
float tr_boss_reward(const tr_tick_sim_t *sim, tr_boss_state_t *st);

/* Summed life / life_max over active boss parts (realLife followers once). */
int32_t tr_boss_life(const tr_tick_sim_t *sim, int32_t boss_type, int32_t *life_max,
                     int32_t *parts);
/* Slot of the main active boss part, -1 when none. */
int32_t tr_boss_main_slot(const tr_tick_sim_t *sim, int32_t boss_type);

#ifdef __cplusplus
}
#endif

#endif
