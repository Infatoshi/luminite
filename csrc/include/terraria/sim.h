// Fixed-capacity mutable simulation storage.
//
// The caller supplies one aligned arena at batch initialization. The module
// performs no allocation. Entity creation claims a fixed slot. Slot-major
// storage keeps one field for the same slot contiguous across environments:
//   index = slot * env_capacity + env
// This is the first CPU layout and the CUDA batch ABI.
//
// This file defines storage and canonical NPC slot order. It does not claim a
// complete NPC checkpoint schema or AI implementation.

#ifndef TERRARIA_SIM_H
#define TERRARIA_SIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "terraria/unified_random.h"

enum {
    TR_SIM_ALIGNMENT = 64,
    TR_MAX_PLAYERS = 1,
    TR_MAX_NPCS = 200,
    TR_MAX_PROJECTILES = 1000,
    TR_MAX_ITEMS = 400,
    TR_MAX_NPC_BUFFS = 20,
    TR_NPC_AI_VALUES = 4,
    TR_NPC_SPAWN_FAILED = TR_MAX_NPCS
};

enum {
    TR_ENTITY_ACTIVE       = UINT64_C(1) << 0,
    TR_NPC_ACTIVE          = UINT64_C(1) << 0,
    TR_NPC_REPLACEABLE     = UINT64_C(1) << 1,
    TR_NPC_NO_GRAVITY      = UINT64_C(1) << 2,
    TR_NPC_NO_TILE_COLLIDE = UINT64_C(1) << 3,
    TR_NPC_COLLIDE_X       = UINT64_C(1) << 4,
    TR_NPC_COLLIDE_Y       = UINT64_C(1) << 5,
    TR_NPC_WET             = UINT64_C(1) << 6,
    TR_NPC_LAVA_WET        = UINT64_C(1) << 7,
    TR_NPC_HONEY_WET       = UINT64_C(1) << 8,
    TR_NPC_SHIMMER_WET     = UINT64_C(1) << 9,
    TR_NPC_FRIENDLY        = UINT64_C(1) << 10,
    TR_NPC_BOSS            = UINT64_C(1) << 11
};

typedef struct {
    uint32_t world_id;
    uint32_t active_npcs;
    uint32_t active_projectiles;
    uint32_t active_items;
    uint64_t tick;
    tr_unified_random_t main_rand;
} tr_sim_env_t;

/* Minimal fixed storage shared by entity families whose full schema is not
 * frozen. Callers address it by an explicit canonical slot. */
typedef struct {
    size_t slot_capacity;
    uint64_t *flags;
    uint32_t *generation;
    int32_t *type;
} tr_basic_entity_batch_t;

/* Mutable NPC fields are separate arrays. Every array has
 * TR_MAX_NPCS * env_capacity elements unless its declaration says otherwise. */
typedef struct {
    uint64_t *flags;
    uint32_t *generation;
    int32_t *type;
    int32_t *net_id;
    int32_t *ai_style;

    float *position_x;
    float *position_y;
    float *velocity_x;
    float *velocity_y;
    float *old_position_x;
    float *old_position_y;
    float *old_velocity_x;
    float *old_velocity_y;

    int32_t *width;
    int32_t *height;
    int32_t *life;
    int32_t *life_max;
    int32_t *damage;
    int32_t *defense;
    int32_t *target;
    int32_t *time_left;
    int32_t *direction;
    int32_t *direction_y;
    int32_t *sprite_direction;

    float *gravity;
    float *max_fall_speed;
    float *scale;
    float *rotation;

    int32_t *frame_x;
    int32_t *frame_y;
    int32_t *frame_width;
    int32_t *frame_height;
    double *frame_counter;

    float *ai[TR_NPC_AI_VALUES];
    float *local_ai[TR_NPC_AI_VALUES];
    int32_t *buff_type[TR_MAX_NPC_BUFFS];
    int32_t *buff_time[TR_MAX_NPC_BUFFS];
    int32_t *player_immunity[TR_MAX_PLAYERS];
} tr_npc_batch_t;

typedef struct {
    size_t env_capacity;
    size_t arena_bytes;
    void *arena;
    tr_sim_env_t *envs;
    tr_npc_batch_t npcs;
    tr_basic_entity_batch_t projectiles;
    tr_basic_entity_batch_t items;
} tr_sim_batch_t;

/* Return the required 64-byte-aligned arena size. */
int tr_sim_batch_bytes(size_t env_capacity, size_t *out_bytes);

/* Bind and clear caller-owned storage. memory and memory_size must cover the
 * value from tr_sim_batch_bytes. memory must be TR_SIM_ALIGNMENT aligned. */
int tr_sim_batch_init(tr_sim_batch_t *batch,
                      void *memory,
                      size_t memory_size,
                      size_t env_capacity);

/* Clear mutable state for one environment. Other environments are unchanged. */
int tr_sim_env_reset(tr_sim_batch_t *batch, size_t env);

/* Slot-major physical index. Returns SIZE_MAX for an invalid pair. */
size_t tr_entity_index(const tr_sim_batch_t *batch,
                       size_t slot,
                       size_t slot_capacity,
                       size_t env);

/* Match NPC.GetAvailableNPCSlot. The first scan selects an inactive slot.
 * The second scan selects TR_NPC_REPLACEABLE. Reverse types scan from slot
 * 199 down to, but not including, start_index. */
int32_t tr_npc_find_spawn_slot(const tr_sim_batch_t *batch,
                               size_t env,
                               int32_t start_index,
                               bool spawn_from_last);

/* Clear one slot, advance its generation, and make it active. Replacing an
 * active replaceable slot does not change active_npcs. This is base slot
 * activation only. SetDefaults, wet collision, RNG, and spawn hooks land with
 * their oracle gates. */
int tr_npc_activate_slot(tr_sim_batch_t *batch,
                         size_t env,
                         int32_t slot,
                         int32_t type,
                         int32_t net_id,
                         int32_t ai_style);

/* Find and activate one base slot without allocation. Returns the canonical
 * failure sentinel 200. This still excludes SetDefaults and spawn side
 * effects, as described above. */
int32_t tr_npc_spawn_base(tr_sim_batch_t *batch,
                          size_t env,
                          int32_t start_index,
                          bool spawn_from_last,
                          int32_t type,
                          int32_t net_id,
                          int32_t ai_style);

int tr_npc_deactivate_slot(tr_sim_batch_t *batch,
                           size_t env,
                           int32_t slot);

typedef void (*tr_npc_update_fn)(tr_sim_batch_t *batch,
                                 size_t env,
                                 int32_t slot,
                                 void *context);

/* Check active state when each slot is reached. A new later slot can run in
 * this call. A new earlier slot waits for the next call. */
int tr_npc_update_slots(tr_sim_batch_t *batch,
                        size_t env,
                        tr_npc_update_fn update,
                        void *context);

#endif
