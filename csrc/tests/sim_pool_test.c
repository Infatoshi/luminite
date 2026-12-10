#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/sim.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

typedef struct {
    int mode;
    int seen[8];
    size_t count;
} update_context_t;

static void update_spawn_probe(tr_sim_batch_t *batch,
                               size_t env,
                               int32_t slot,
                               void *opaque) {
    update_context_t *context = (update_context_t *)opaque;
    if (context->count < sizeof(context->seen) / sizeof(context->seen[0]))
        context->seen[context->count++] = slot;
    if ((context->mode == 1 && slot == 0) ||
        (context->mode == 2 && slot == 2)) {
        int32_t new_slot = tr_npc_find_spawn_slot(batch, env, 0, false);
        if (new_slot != TR_NPC_SPAWN_FAILED)
            (void)tr_npc_activate_slot(batch, env, new_slot, 1, 1, 1);
    }
}

static int pointer_is_aligned(const void *pointer) {
    return ((uintptr_t)pointer & ((uintptr_t)TR_SIM_ALIGNMENT - 1u)) == 0;
}

int main(void) {
    size_t bytes = 0;
    CHECK(tr_sim_batch_bytes(0, &bytes) == -1);
    CHECK(tr_sim_batch_bytes(SIZE_MAX, &bytes) == -1);
    CHECK(tr_sim_batch_bytes(3, &bytes) == 0);
    CHECK(bytes > 0);
    CHECK(bytes % TR_SIM_ALIGNMENT == 0);

    size_t allocation_bytes = bytes + TR_SIM_ALIGNMENT;
    void *memory = aligned_alloc(TR_SIM_ALIGNMENT, allocation_bytes);
    CHECK(memory != NULL);
    memset(memory, 0xa5, allocation_bytes);

    tr_sim_batch_t batch;
    CHECK(tr_sim_batch_init(&batch, (uint8_t *)memory + 1, bytes, 3) == -1);
    CHECK(tr_sim_batch_init(&batch, memory, bytes - 1, 3) == -1);
    CHECK(tr_sim_batch_init(&batch, memory, bytes, 3) == 0);
    CHECK(batch.env_capacity == 3);
    CHECK(batch.arena == memory);
    CHECK(batch.arena_bytes == bytes);
    CHECK(pointer_is_aligned(batch.envs));
    CHECK(pointer_is_aligned(batch.npcs.flags));
    CHECK(pointer_is_aligned(batch.npcs.frame_counter));
    CHECK(pointer_is_aligned(batch.npcs.buff_time[TR_MAX_NPC_BUFFS - 1]));
    CHECK(pointer_is_aligned(batch.projectiles.flags));
    CHECK(pointer_is_aligned(batch.items.type));

    for (size_t i = 0; i < bytes; i++)
        CHECK(((uint8_t *)memory)[i] == 0);
    for (size_t i = bytes; i < allocation_bytes; i++)
        CHECK(((uint8_t *)memory)[i] == 0xa5);

    CHECK(tr_entity_index(&batch, 0, TR_MAX_NPCS, 0) == 0);
    CHECK(tr_entity_index(&batch, 0, TR_MAX_NPCS, 2) == 2);
    CHECK(tr_entity_index(&batch, 1, TR_MAX_NPCS, 0) == 3);
    CHECK(tr_entity_index(&batch, TR_MAX_NPCS, TR_MAX_NPCS, 0) == SIZE_MAX);
    CHECK(tr_entity_index(&batch, 0, TR_MAX_NPCS, 3) == SIZE_MAX);

    CHECK(tr_npc_spawn_base(&batch, 0, 0, false, 1, 1, 1) == 0);
    CHECK(batch.envs[0].active_npcs == 1);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, false) == 1);
    size_t npc0 = tr_entity_index(&batch, 0, TR_MAX_NPCS, 0);
    CHECK(batch.npcs.generation[npc0] == 1);
    batch.npcs.position_x[npc0] = 12.0f;
    CHECK(tr_npc_activate_slot(&batch, 0, 0, 2, 2, 3) == 0);
    CHECK(batch.envs[0].active_npcs == 1);
    CHECK(batch.npcs.generation[npc0] == 2);
    CHECK(batch.npcs.position_x[npc0] == 0.0f);
    CHECK(batch.npcs.type[npc0] == 2);

    CHECK(tr_sim_env_reset(&batch, 0) == 0);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, true) == 199);
    for (int32_t slot = 1; slot < TR_MAX_NPCS; slot++)
        CHECK(tr_npc_activate_slot(&batch, 0, slot, 1, 1, 1) == 0);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, true) == TR_NPC_SPAWN_FAILED);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, false) == 0);
    CHECK(tr_npc_activate_slot(&batch, 0, 0, 1, 1, 1) == 0);
    CHECK(batch.envs[0].active_npcs == TR_MAX_NPCS);
    size_t slot37 = tr_entity_index(&batch, 37, TR_MAX_NPCS, 0);
    size_t slot198 = tr_entity_index(&batch, 198, TR_MAX_NPCS, 0);
    batch.npcs.flags[slot37] |= TR_NPC_REPLACEABLE;
    batch.npcs.flags[slot198] |= TR_NPC_REPLACEABLE;
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, false) == 37);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, 0, true) == 198);
    uint32_t old_generation = batch.npcs.generation[slot37];
    CHECK(tr_npc_activate_slot(&batch, 0, 37, 4, 4, 4) == 0);
    CHECK(batch.envs[0].active_npcs == TR_MAX_NPCS);
    CHECK(batch.npcs.generation[slot37] == old_generation + 1u);
    CHECK((batch.npcs.flags[slot37] & TR_NPC_REPLACEABLE) == 0);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, -1, false) == TR_NPC_SPAWN_FAILED);
    CHECK(tr_npc_find_spawn_slot(&batch, 0, TR_MAX_NPCS, false) == TR_NPC_SPAWN_FAILED);

    CHECK(tr_npc_activate_slot(&batch, 1, 9, 77, 77, 3) == 0);
    size_t env1_slot9 = tr_entity_index(&batch, 9, TR_MAX_NPCS, 1);
    batch.npcs.position_y[env1_slot9] = 99.0f;
    batch.envs[1].world_id = 42;
    CHECK(tr_sim_env_reset(&batch, 0) == 0);
    CHECK((batch.npcs.flags[env1_slot9] & TR_NPC_ACTIVE) != 0);
    CHECK(batch.npcs.type[env1_slot9] == 77);
    CHECK(batch.npcs.position_y[env1_slot9] == 99.0f);
    CHECK(batch.envs[1].world_id == 42);

    update_context_t context = { .mode = 1 };
    CHECK(tr_npc_activate_slot(&batch, 0, 0, 1, 1, 1) == 0);
    CHECK(tr_npc_update_slots(&batch, 0, update_spawn_probe, &context) == 0);
    CHECK(context.count == 2);
    CHECK(context.seen[0] == 0);
    CHECK(context.seen[1] == 1);

    CHECK(tr_sim_env_reset(&batch, 0) == 0);
    context = (update_context_t){ .mode = 2 };
    CHECK(tr_npc_activate_slot(&batch, 0, 2, 1, 1, 1) == 0);
    CHECK(tr_npc_update_slots(&batch, 0, update_spawn_probe, &context) == 0);
    CHECK(context.count == 1);
    CHECK(context.seen[0] == 2);
    CHECK((batch.npcs.flags[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] &
           TR_NPC_ACTIVE) != 0);

    CHECK(tr_npc_deactivate_slot(&batch, 1, 9) == 0);
    CHECK(batch.envs[1].active_npcs == 0);
    CHECK((batch.npcs.flags[env1_slot9] & TR_NPC_ACTIVE) == 0);

    size_t projectile_env2 = tr_entity_index(&batch, 12, TR_MAX_PROJECTILES, 2);
    size_t item_env2 = tr_entity_index(&batch, 7, TR_MAX_ITEMS, 2);
    batch.projectiles.flags[projectile_env2] = TR_ENTITY_ACTIVE;
    batch.projectiles.type[projectile_env2] = 91;
    batch.items.flags[item_env2] = TR_ENTITY_ACTIVE;
    batch.items.type[item_env2] = 8;
    CHECK(tr_sim_env_reset(&batch, 0) == 0);
    CHECK(batch.projectiles.type[projectile_env2] == 91);
    CHECK(batch.items.type[item_env2] == 8);

    free(memory);
    puts("sim_pool_test: PASS");
    return 0;
}
