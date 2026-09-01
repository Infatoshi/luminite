// NPC targeting and Entity distance helpers used by AI.
//
// Oracle: NPC.TargetClosest, NPC.GetTargetData, NPC.CountNPCS, NPC.AnyNPCs,
// Entity.DirectionTo, Entity.Distance, and the other Entity direction helpers.
// Player slots are not in sim.h (TR_MAX_PLAYERS is 1). Callers pass a
// 255-slot player view that mirrors Main.player[0..254]. NPC slots live in
// the sim batch. No allocation.

#ifndef TERRARIA_NPC_HELPER_H
#define TERRARIA_NPC_HELPER_H

#include "terraria/sim.h"

#include <stdint.h>

enum {
    TR_NPC_ID_COUNT = 688,
    TR_NPC_HELPER_PLAYER_SLOTS = 255
};

enum {
    TR_NPC_TARGET_NONE = 0,
    TR_NPC_TARGET_PLAYER = 1,
    TR_NPC_TARGET_NPC = 2,
    TR_NPC_TARGET_PLAYER_TANK_PET = 3
};

typedef struct {
    uint8_t active;
    uint8_t dead;
    uint8_t ghost;
    int32_t width;
    int32_t height;
    float position_x;
    float position_y;
    float velocity_x;
    float velocity_y;
    int32_t aggro;
    int32_t tank_pet;
    int32_t item_animation;
    uint8_t npc_type_no_aggro;
} tr_npc_helper_player_t;

typedef struct {
    int32_t old_target;
    int32_t old_direction;
    int32_t old_direction_y;
    uint8_t confused;
    uint8_t net_update;
    int32_t target_rect_x;
    int32_t target_rect_y;
    int32_t target_rect_w;
    int32_t target_rect_h;
} tr_npc_helper_npc_extra_t;

typedef struct {
    int32_t type;
    float position_x;
    float position_y;
    int32_t width;
    int32_t height;
} tr_npc_aimed_target_t;

void tr_npc_helper_player_clear(tr_npc_helper_player_t *player);

void tr_entity_center(float pos_x, float pos_y, int32_t width, int32_t height,
                      float *out_x, float *out_y);

void tr_vector2_normalize(float x, float y, float *out_x, float *out_y);

void tr_entity_direction_to(float pos_x, float pos_y, int32_t width, int32_t height,
                            float dest_x, float dest_y,
                            float *out_x, float *out_y);

void tr_entity_direction_from(float pos_x, float pos_y, int32_t width, int32_t height,
                              float source_x, float source_y,
                              float *out_x, float *out_y);

float tr_entity_distance(float pos_x, float pos_y, int32_t width, int32_t height,
                         float other_x, float other_y);

float tr_entity_distance_sq(float pos_x, float pos_y, int32_t width, int32_t height,
                            float other_x, float other_y);

float tr_entity_angle_to(float pos_x, float pos_y, int32_t width, int32_t height,
                         float dest_x, float dest_y);

float tr_entity_angle_from(float pos_x, float pos_y, int32_t width, int32_t height,
                           float source_x, float source_y);

int tr_entity_within_range(float pos_x, float pos_y, int32_t width, int32_t height,
                           float target_x, float target_y, float max_range);

int tr_npc_uses_new_targetting(int32_t type);

int32_t tr_npc_count_npcs(const tr_sim_batch_t *batch, size_t env, int32_t type);

int tr_npc_any_npcs(const tr_sim_batch_t *batch, size_t env, int32_t type);

int tr_npc_has_player_target(int32_t target);

int tr_npc_has_npc_target(int32_t target);

int tr_npc_has_valid_target(const tr_sim_batch_t *batch, size_t env, int32_t slot,
                            const tr_npc_helper_player_t *players,
                            int32_t player_count);

void tr_npc_target_closest(tr_sim_batch_t *batch, size_t env, int32_t slot,
                           tr_npc_helper_player_t *players,
                           int32_t player_count,
                           tr_npc_helper_npc_extra_t *extra,
                           int face_target);

void tr_npc_get_target_data(const tr_sim_batch_t *batch, size_t env, int32_t slot,
                            const tr_npc_helper_player_t *players,
                            int32_t player_count,
                            int ignore_player_tank_pets,
                            tr_npc_aimed_target_t *out);

#endif
