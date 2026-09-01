#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/npc_helper.h"
#include "terraria/sim.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static void write_npc(tr_sim_batch_t *batch, int32_t slot, int active, int32_t type,
                      int32_t width, int32_t height, float x, float y)
{
    size_t index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, 0);
    batch->npcs.flags[index] = active ? TR_NPC_ACTIVE : 0;
    batch->npcs.type[index] = type;
    batch->npcs.width[index] = width;
    batch->npcs.height[index] = height;
    batch->npcs.position_x[index] = x;
    batch->npcs.position_y[index] = y;
    batch->npcs.direction[index] = 1;
    batch->npcs.target[index] = 0;
}

int main(void)
{
    size_t bytes = 0;
    void *memory;
    tr_sim_batch_t batch;
    tr_npc_helper_player_t players[TR_NPC_HELPER_PLAYER_SLOTS];
    tr_npc_helper_npc_extra_t extra;
    tr_npc_aimed_target_t td;
    float dx;
    float dy;
    int32_t i;

    CHECK(tr_sim_batch_bytes(1, &bytes) == 0);
    memory = aligned_alloc(TR_SIM_ALIGNMENT, bytes);
    CHECK(memory != NULL);
    CHECK(tr_sim_batch_init(&batch, memory, bytes, 1) == 0);

    for (i = 0; i < TR_NPC_HELPER_PLAYER_SLOTS; i++)
        tr_npc_helper_player_clear(&players[i]);

    write_npc(&batch, 0, 1, 1, 18, 40, 0.0f, 0.0f);
    write_npc(&batch, 1, 1, 1, 18, 40, 100.0f, 0.0f);
    CHECK(tr_npc_count_npcs(&batch, 0, 1) == 2);
    CHECK(tr_npc_count_npcs(&batch, 0, 2) == 0);
    CHECK(tr_npc_any_npcs(&batch, 0, 1) == 1);
    CHECK(tr_npc_any_npcs(&batch, 0, 2) == 0);
    write_npc(&batch, 0, 0, 1, 18, 40, 0.0f, 0.0f);
    CHECK(tr_npc_count_npcs(&batch, 0, 1) == 1);
    CHECK(tr_npc_any_npcs(&batch, 0, 1) == 1);

    tr_entity_direction_to(0.0f, 0.0f, 18, 40, 109.0f, 20.0f, &dx, &dy);
    CHECK(dx == 1.0f);
    CHECK(dy == 0.0f);
    CHECK(tr_entity_distance(0.0f, 0.0f, 18, 40, 109.0f, 20.0f) == 100.0f);

    CHECK(tr_npc_uses_new_targetting(1) == 0);
    CHECK(tr_npc_uses_new_targetting(210) == 1);
    CHECK(tr_npc_uses_new_targetting(211) == 1);
    CHECK(tr_npc_uses_new_targetting(-1) == 0);
    CHECK(tr_npc_uses_new_targetting(688) == 0);

    write_npc(&batch, 0, 1, 1, 18, 40, 0.0f, 0.0f);
    players[0].active = 1;
    players[0].width = 20;
    players[0].height = 42;
    players[0].position_x = 400.0f;
    players[0].position_y = 0.0f;
    players[0].tank_pet = -1;
    players[1].active = 1;
    players[1].width = 20;
    players[1].height = 42;
    players[1].position_x = 40.0f;
    players[1].position_y = 0.0f;
    players[1].tank_pet = -1;
    memset(&extra, 0, sizeof(extra));
    tr_npc_target_closest(&batch, 0, 0, players, TR_NPC_HELPER_PLAYER_SLOTS, &extra, 1);
    CHECK(batch.npcs.target[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] == 1);
    CHECK(batch.npcs.direction[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] == 1);

    tr_npc_get_target_data(&batch, 0, 0, players, TR_NPC_HELPER_PLAYER_SLOTS, 1, &td);
    CHECK(td.type == TR_NPC_TARGET_PLAYER);
    CHECK(td.width == 20);
    CHECK(td.height == 42);
    CHECK(td.position_x == 40.0f);

    players[0].active = 0;
    players[1].active = 0;
    batch.npcs.target[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] = 0;
    tr_npc_get_target_data(&batch, 0, 0, players, TR_NPC_HELPER_PLAYER_SLOTS, 1, &td);
    CHECK(td.type == TR_NPC_TARGET_NONE);
    CHECK(td.width == 0);

    memset(&extra, 0, sizeof(extra));
    batch.npcs.direction[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] = 1;
    batch.npcs.target[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] = 0;
    players[0].active = 1;
    players[0].position_x = 0.0f;
    tr_npc_target_closest(&batch, 0, 0, players, TR_NPC_HELPER_PLAYER_SLOTS, &extra, 0);
    CHECK(batch.npcs.direction[tr_entity_index(&batch, 0, TR_MAX_NPCS, 0)] == 1);

    free(memory);
    printf("PASS npc_helper_test\n");
    return 0;
}
