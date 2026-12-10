#include <stdint.h>
#include <string.h>

#include "terraria/sim.h"

#define NPC_FIELDS(X) \
    X(flags, uint64_t) \
    X(generation, uint32_t) \
    X(type, int32_t) \
    X(net_id, int32_t) \
    X(ai_style, int32_t) \
    X(position_x, float) \
    X(position_y, float) \
    X(velocity_x, float) \
    X(velocity_y, float) \
    X(old_position_x, float) \
    X(old_position_y, float) \
    X(old_velocity_x, float) \
    X(old_velocity_y, float) \
    X(width, int32_t) \
    X(height, int32_t) \
    X(life, int32_t) \
    X(life_max, int32_t) \
    X(damage, int32_t) \
    X(defense, int32_t) \
    X(target, int32_t) \
    X(time_left, int32_t) \
    X(direction, int32_t) \
    X(direction_y, int32_t) \
    X(sprite_direction, int32_t) \
    X(gravity, float) \
    X(max_fall_speed, float) \
    X(scale, float) \
    X(rotation, float) \
    X(frame_x, int32_t) \
    X(frame_y, int32_t) \
    X(frame_width, int32_t) \
    X(frame_height, int32_t) \
    X(frame_counter, double)

static int add_size(size_t *offset, size_t count, size_t element_bytes) {
    const size_t mask = (size_t)TR_SIM_ALIGNMENT - 1u;
    if (*offset > SIZE_MAX - mask) return -1;
    size_t aligned = (*offset + mask) & ~mask;
    if (count != 0 && element_bytes > SIZE_MAX / count) return -1;
    size_t bytes = count * element_bytes;
    if (aligned > SIZE_MAX - bytes) return -1;
    *offset = aligned + bytes;
    return 0;
}

static int finish_size(size_t *offset) {
    const size_t mask = (size_t)TR_SIM_ALIGNMENT - 1u;
    if (*offset > SIZE_MAX - mask) return -1;
    *offset = (*offset + mask) & ~mask;
    return 0;
}

static int multiply(size_t a, size_t b, size_t *out) {
    if (a != 0 && b > SIZE_MAX / a) return -1;
    *out = a * b;
    return 0;
}

static int count_layout(size_t env_capacity, size_t *out_bytes) {
    size_t npc_count;
    size_t projectile_count;
    size_t item_count;
    size_t offset = 0;
    if (multiply(env_capacity, TR_MAX_NPCS, &npc_count) != 0) return -1;
    if (multiply(env_capacity, TR_MAX_PROJECTILES, &projectile_count) != 0) return -1;
    if (multiply(env_capacity, TR_MAX_ITEMS, &item_count) != 0) return -1;

    if (add_size(&offset, env_capacity, sizeof(tr_sim_env_t)) != 0) return -1;
#define COUNT_NPC_FIELD(name, type) \
    if (add_size(&offset, npc_count, sizeof(type)) != 0) return -1;
    NPC_FIELDS(COUNT_NPC_FIELD)
#undef COUNT_NPC_FIELD
    for (size_t i = 0; i < TR_NPC_AI_VALUES; i++) {
        if (add_size(&offset, npc_count, sizeof(float)) != 0) return -1;
        if (add_size(&offset, npc_count, sizeof(float)) != 0) return -1;
    }
    for (size_t i = 0; i < TR_MAX_NPC_BUFFS; i++) {
        if (add_size(&offset, npc_count, sizeof(int32_t)) != 0) return -1;
        if (add_size(&offset, npc_count, sizeof(int32_t)) != 0) return -1;
    }
    for (size_t i = 0; i < TR_MAX_PLAYERS; i++) {
        if (add_size(&offset, npc_count, sizeof(int32_t)) != 0) return -1;
    }

    if (add_size(&offset, projectile_count, sizeof(uint64_t)) != 0) return -1;
    if (add_size(&offset, projectile_count, sizeof(uint32_t)) != 0) return -1;
    if (add_size(&offset, projectile_count, sizeof(int32_t)) != 0) return -1;
    if (add_size(&offset, item_count, sizeof(uint64_t)) != 0) return -1;
    if (add_size(&offset, item_count, sizeof(uint32_t)) != 0) return -1;
    if (add_size(&offset, item_count, sizeof(int32_t)) != 0) return -1;
    if (finish_size(&offset) != 0) return -1;
    *out_bytes = offset;
    return 0;
}

int tr_sim_batch_bytes(size_t env_capacity, size_t *out_bytes) {
    if (!out_bytes || env_capacity == 0) return -1;
    return count_layout(env_capacity, out_bytes);
}

static int take(void *memory,
                size_t memory_size,
                size_t *offset,
                size_t count,
                size_t element_bytes,
                void **out) {
    size_t before = *offset;
    if (add_size(offset, count, element_bytes) != 0) return -1;
    size_t bytes = count * element_bytes;
    size_t aligned = *offset - bytes;
    if (aligned < before || *offset > memory_size) return -1;
    *out = (uint8_t *)memory + aligned;
    return 0;
}

int tr_sim_batch_init(tr_sim_batch_t *batch,
                      void *memory,
                      size_t memory_size,
                      size_t env_capacity) {
    size_t required;
    size_t npc_count;
    size_t projectile_count;
    size_t item_count;
    size_t offset = 0;
    void *field;
    if (!batch || !memory) return -1;
    if (((uintptr_t)memory & ((uintptr_t)TR_SIM_ALIGNMENT - 1u)) != 0) return -1;
    if (tr_sim_batch_bytes(env_capacity, &required) != 0) return -1;
    if (memory_size < required) return -1;
    if (multiply(env_capacity, TR_MAX_NPCS, &npc_count) != 0) return -1;
    if (multiply(env_capacity, TR_MAX_PROJECTILES, &projectile_count) != 0) return -1;
    if (multiply(env_capacity, TR_MAX_ITEMS, &item_count) != 0) return -1;

    memset(batch, 0, sizeof(*batch));
    memset(memory, 0, required);
    batch->env_capacity = env_capacity;
    batch->arena_bytes = required;
    batch->arena = memory;

    if (take(memory, memory_size, &offset, env_capacity,
             sizeof(tr_sim_env_t), &field) != 0) return -1;
    batch->envs = (tr_sim_env_t *)field;

#define BIND_NPC_FIELD(name, type) \
    do { \
        if (take(memory, memory_size, &offset, npc_count, \
                 sizeof(type), &field) != 0) return -1; \
        batch->npcs.name = (type *)field; \
    } while (0);
    NPC_FIELDS(BIND_NPC_FIELD)
#undef BIND_NPC_FIELD

    for (size_t i = 0; i < TR_NPC_AI_VALUES; i++) {
        if (take(memory, memory_size, &offset, npc_count,
                 sizeof(float), &field) != 0) return -1;
        batch->npcs.ai[i] = (float *)field;
        if (take(memory, memory_size, &offset, npc_count,
                 sizeof(float), &field) != 0) return -1;
        batch->npcs.local_ai[i] = (float *)field;
    }
    for (size_t i = 0; i < TR_MAX_NPC_BUFFS; i++) {
        if (take(memory, memory_size, &offset, npc_count,
                 sizeof(int32_t), &field) != 0) return -1;
        batch->npcs.buff_type[i] = (int32_t *)field;
        if (take(memory, memory_size, &offset, npc_count,
                 sizeof(int32_t), &field) != 0) return -1;
        batch->npcs.buff_time[i] = (int32_t *)field;
    }
    for (size_t i = 0; i < TR_MAX_PLAYERS; i++) {
        if (take(memory, memory_size, &offset, npc_count,
                 sizeof(int32_t), &field) != 0) return -1;
        batch->npcs.player_immunity[i] = (int32_t *)field;
    }

    batch->projectiles.slot_capacity = TR_MAX_PROJECTILES;
    if (take(memory, memory_size, &offset, projectile_count,
             sizeof(uint64_t), &field) != 0) return -1;
    batch->projectiles.flags = (uint64_t *)field;
    if (take(memory, memory_size, &offset, projectile_count,
             sizeof(uint32_t), &field) != 0) return -1;
    batch->projectiles.generation = (uint32_t *)field;
    if (take(memory, memory_size, &offset, projectile_count,
             sizeof(int32_t), &field) != 0) return -1;
    batch->projectiles.type = (int32_t *)field;

    batch->items.slot_capacity = TR_MAX_ITEMS;
    if (take(memory, memory_size, &offset, item_count,
             sizeof(uint64_t), &field) != 0) return -1;
    batch->items.flags = (uint64_t *)field;
    if (take(memory, memory_size, &offset, item_count,
             sizeof(uint32_t), &field) != 0) return -1;
    batch->items.generation = (uint32_t *)field;
    if (take(memory, memory_size, &offset, item_count,
             sizeof(int32_t), &field) != 0) return -1;
    batch->items.type = (int32_t *)field;

    if (finish_size(&offset) != 0 || offset != required) return -1;
    return 0;
}

size_t tr_entity_index(const tr_sim_batch_t *batch,
                       size_t slot,
                       size_t slot_capacity,
                       size_t env) {
    if (!batch || env >= batch->env_capacity || slot >= slot_capacity)
        return SIZE_MAX;
    return slot * batch->env_capacity + env;
}

static void clear_npc_at(tr_sim_batch_t *batch, size_t index, bool clear_generation) {
    uint32_t generation = batch->npcs.generation[index];
#define CLEAR_NPC_FIELD(name, type) batch->npcs.name[index] = (type)0;
    NPC_FIELDS(CLEAR_NPC_FIELD)
#undef CLEAR_NPC_FIELD
    for (size_t i = 0; i < TR_NPC_AI_VALUES; i++) {
        batch->npcs.ai[i][index] = 0.0f;
        batch->npcs.local_ai[i][index] = 0.0f;
    }
    for (size_t i = 0; i < TR_MAX_NPC_BUFFS; i++) {
        batch->npcs.buff_type[i][index] = 0;
        batch->npcs.buff_time[i][index] = 0;
    }
    for (size_t i = 0; i < TR_MAX_PLAYERS; i++)
        batch->npcs.player_immunity[i][index] = 0;
    if (!clear_generation) batch->npcs.generation[index] = generation;
}

static void clear_basic_at(tr_basic_entity_batch_t *pool, size_t index) {
    pool->flags[index] = 0;
    pool->generation[index] = 0;
    pool->type[index] = 0;
}

int tr_sim_env_reset(tr_sim_batch_t *batch, size_t env) {
    if (!batch || env >= batch->env_capacity) return -1;
    memset(&batch->envs[env], 0, sizeof(batch->envs[env]));
    for (size_t slot = 0; slot < TR_MAX_NPCS; slot++) {
        size_t index = tr_entity_index(batch, slot, TR_MAX_NPCS, env);
        clear_npc_at(batch, index, true);
    }
    for (size_t slot = 0; slot < TR_MAX_PROJECTILES; slot++) {
        size_t index = tr_entity_index(batch, slot, TR_MAX_PROJECTILES, env);
        clear_basic_at(&batch->projectiles, index);
    }
    for (size_t slot = 0; slot < TR_MAX_ITEMS; slot++) {
        size_t index = tr_entity_index(batch, slot, TR_MAX_ITEMS, env);
        clear_basic_at(&batch->items, index);
    }
    return 0;
}

static bool npc_flag(const tr_sim_batch_t *batch,
                     size_t env,
                     int32_t slot,
                     uint64_t flag) {
    size_t index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    return index != SIZE_MAX && (batch->npcs.flags[index] & flag) != 0;
}

int32_t tr_npc_find_spawn_slot(const tr_sim_batch_t *batch,
                               size_t env,
                               int32_t start_index,
                               bool spawn_from_last) {
    if (!batch || env >= batch->env_capacity) return TR_NPC_SPAWN_FAILED;
    int32_t begin = start_index;
    int32_t end = TR_MAX_NPCS;
    int32_t step = 1;
    if (spawn_from_last) {
        if (start_index < 0 || start_index >= TR_MAX_NPCS)
            return TR_NPC_SPAWN_FAILED;
        begin = TR_MAX_NPCS - 1;
        end = start_index;
        step = -1;
    }
    else if (start_index < 0 || start_index > TR_MAX_NPCS) {
        return TR_NPC_SPAWN_FAILED;
    }

    for (int32_t slot = begin; slot != end; slot += step) {
        if (!npc_flag(batch, env, slot, TR_NPC_ACTIVE)) return slot;
    }
    for (int32_t slot = begin; slot != end; slot += step) {
        if (npc_flag(batch, env, slot, TR_NPC_REPLACEABLE)) return slot;
    }
    return TR_NPC_SPAWN_FAILED;
}

int tr_npc_activate_slot(tr_sim_batch_t *batch,
                         size_t env,
                         int32_t slot,
                         int32_t type,
                         int32_t net_id,
                         int32_t ai_style) {
    if (!batch || env >= batch->env_capacity || slot < 0 || slot >= TR_MAX_NPCS)
        return -1;
    size_t index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    bool was_active = (batch->npcs.flags[index] & TR_NPC_ACTIVE) != 0;
    uint32_t generation = batch->npcs.generation[index] + 1u;
    if (generation == 0) generation = 1;
    clear_npc_at(batch, index, false);
    batch->npcs.generation[index] = generation;
    batch->npcs.flags[index] = TR_NPC_ACTIVE;
    batch->npcs.type[index] = type;
    batch->npcs.net_id[index] = net_id;
    batch->npcs.ai_style[index] = ai_style;
    if (!was_active) batch->envs[env].active_npcs++;
    return 0;
}

int32_t tr_npc_spawn_base(tr_sim_batch_t *batch,
                          size_t env,
                          int32_t start_index,
                          bool spawn_from_last,
                          int32_t type,
                          int32_t net_id,
                          int32_t ai_style) {
    int32_t slot = tr_npc_find_spawn_slot(batch, env, start_index,
                                          spawn_from_last);
    if (slot == TR_NPC_SPAWN_FAILED) return slot;
    if (tr_npc_activate_slot(batch, env, slot, type, net_id, ai_style) != 0)
        return TR_NPC_SPAWN_FAILED;
    return slot;
}

int tr_npc_deactivate_slot(tr_sim_batch_t *batch,
                           size_t env,
                           int32_t slot) {
    if (!batch || env >= batch->env_capacity || slot < 0 || slot >= TR_MAX_NPCS)
        return -1;
    size_t index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    if ((batch->npcs.flags[index] & TR_NPC_ACTIVE) != 0) {
        batch->npcs.flags[index] &= ~(uint64_t)TR_NPC_ACTIVE;
        if (batch->envs[env].active_npcs > 0) batch->envs[env].active_npcs--;
    }
    return 0;
}

int tr_npc_update_slots(tr_sim_batch_t *batch,
                        size_t env,
                        tr_npc_update_fn update,
                        void *context) {
    if (!batch || !update || env >= batch->env_capacity) return -1;
    for (int32_t slot = 0; slot < TR_MAX_NPCS; slot++) {
        if (npc_flag(batch, env, slot, TR_NPC_ACTIVE))
            update(batch, env, slot, context);
    }
    return 0;
}
