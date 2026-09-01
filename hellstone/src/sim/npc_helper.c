#include "terraria/npc_helper.h"

#include "terraria/numeric.h"

#include <math.h>
#include <string.h>

#include "npc_helper_sets.inc"

_Static_assert((int)TR_NPC_ID_COUNT == (int)TR_NPC_HELPER_SET_COUNT,
               "NPCID.Count must match the generated UsesNewTargetting table");
_Static_assert(sizeof(k_npc_uses_new_targetting) == (size_t)TR_NPC_ID_COUNT,
               "UsesNewTargetting table width");

void tr_npc_helper_player_clear(tr_npc_helper_player_t *player)
{
    if (!player)
        return;
    memset(player, 0, sizeof(*player));
    player->tank_pet = -1;
}

void tr_entity_center(float pos_x, float pos_y, int32_t width, int32_t height,
                      float *out_x, float *out_y)
{
    if (out_x)
        *out_x = pos_x + (float)(width / 2);
    if (out_y)
        *out_y = pos_y + (float)(height / 2);
}

void tr_vector2_normalize(float x, float y, float *out_x, float *out_y)
{
    float len2 = (x * x) + (y * y);
    float inv = 1.0f / (float)sqrt((double)len2);
    if (out_x)
        *out_x = x * inv;
    if (out_y)
        *out_y = y * inv;
}

void tr_entity_direction_to(float pos_x, float pos_y, int32_t width, int32_t height,
                            float dest_x, float dest_y,
                            float *out_x, float *out_y)
{
    float cx;
    float cy;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    tr_vector2_normalize(dest_x - cx, dest_y - cy, out_x, out_y);
}

void tr_entity_direction_from(float pos_x, float pos_y, int32_t width, int32_t height,
                              float source_x, float source_y,
                              float *out_x, float *out_y)
{
    float cx;
    float cy;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    tr_vector2_normalize(cx - source_x, cy - source_y, out_x, out_y);
}

float tr_entity_distance(float pos_x, float pos_y, int32_t width, int32_t height,
                         float other_x, float other_y)
{
    float cx;
    float cy;
    float v1;
    float v2;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    v1 = cx - other_x;
    v2 = cy - other_y;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

float tr_entity_distance_sq(float pos_x, float pos_y, int32_t width, int32_t height,
                            float other_x, float other_y)
{
    float cx;
    float cy;
    float v1;
    float v2;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    v1 = cx - other_x;
    v2 = cy - other_y;
    return (v1 * v1) + (v2 * v2);
}

float tr_entity_angle_to(float pos_x, float pos_y, int32_t width, int32_t height,
                         float dest_x, float dest_y)
{
    float cx;
    float cy;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    return (float)atan2((double)(dest_y - cy), (double)(dest_x - cx));
}

float tr_entity_angle_from(float pos_x, float pos_y, int32_t width, int32_t height,
                           float source_x, float source_y)
{
    float cx;
    float cy;
    tr_entity_center(pos_x, pos_y, width, height, &cx, &cy);
    return (float)atan2((double)(cy - source_y), (double)(cx - source_x));
}

int tr_entity_within_range(float pos_x, float pos_y, int32_t width, int32_t height,
                           float target_x, float target_y, float max_range)
{
    return tr_entity_distance_sq(pos_x, pos_y, width, height, target_x, target_y)
        <= max_range * max_range;
}

int tr_npc_uses_new_targetting(int32_t type)
{
    if (type < 0 || type >= TR_NPC_ID_COUNT)
        return 0;
    return k_npc_uses_new_targetting[type] != 0;
}

static int npc_active_at(const tr_sim_batch_t *batch, size_t env, int32_t slot)
{
    size_t index;
    if (!batch || slot < 0 || slot >= TR_MAX_NPCS)
        return 0;
    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    if (index == SIZE_MAX)
        return 0;
    return (batch->npcs.flags[index] & TR_NPC_ACTIVE) != 0;
}

int32_t tr_npc_count_npcs(const tr_sim_batch_t *batch, size_t env, int32_t type)
{
    int32_t num = 0;
    int32_t i;
    if (!batch)
        return 0;
    for (i = 0; i < TR_MAX_NPCS; i++) {
        size_t index = tr_entity_index(batch, (size_t)i, TR_MAX_NPCS, env);
        if (index == SIZE_MAX)
            continue;
        if ((batch->npcs.flags[index] & TR_NPC_ACTIVE) != 0
            && batch->npcs.type[index] == type)
            num++;
    }
    return num;
}

int tr_npc_any_npcs(const tr_sim_batch_t *batch, size_t env, int32_t type)
{
    int32_t i;
    if (!batch)
        return 0;
    for (i = 0; i < TR_MAX_NPCS; i++) {
        size_t index = tr_entity_index(batch, (size_t)i, TR_MAX_NPCS, env);
        if (index == SIZE_MAX)
            continue;
        if ((batch->npcs.flags[index] & TR_NPC_ACTIVE) != 0
            && batch->npcs.type[index] == type)
            return 1;
    }
    return 0;
}

int tr_npc_has_player_target(int32_t target)
{
    if (target >= 0)
        return target < TR_NPC_HELPER_PLAYER_SLOTS;
    return 0;
}

int tr_npc_has_npc_target(int32_t target)
{
    if (target >= 300)
        return target < 500;
    return 0;
}

static int player_slot_ok(int32_t slot, int32_t player_count)
{
    return slot >= 0 && slot < player_count && slot < TR_NPC_HELPER_PLAYER_SLOTS;
}

int tr_npc_has_valid_target(const tr_sim_batch_t *batch, size_t env, int32_t slot,
                            const tr_npc_helper_player_t *players,
                            int32_t player_count)
{
    size_t index;
    int32_t target;
    int32_t type;
    int has_player;
    if (!batch || !players || slot < 0 || slot >= TR_MAX_NPCS)
        return 0;
    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    if (index == SIZE_MAX)
        return 0;
    target = batch->npcs.target[index];
    type = batch->npcs.type[index];
    has_player = tr_npc_has_player_target(target);
    if (!has_player
        || !player_slot_ok(target, player_count)
        || !players[target].active
        || players[target].dead
        || players[target].ghost) {
        if (tr_npc_uses_new_targetting(type) && tr_npc_has_npc_target(target)) {
            int32_t npc_slot = target - 300;
            return npc_active_at(batch, env, npc_slot);
        }
        return 0;
    }
    return 1;
}

static float tracking_abs_span(float player_pos, int32_t player_size,
                               float npc_pos, int32_t npc_size)
{
    return fabsf(player_pos + (float)(player_size / 2) - npc_pos
                 + (float)(npc_size / 2));
}

static void try_tracking_target(tr_sim_batch_t *batch, size_t env, int32_t slot,
                                tr_npc_helper_player_t *players,
                                float *distance, float *real_dist, int *t,
                                int32_t *tank_target, int32_t j)
{
    size_t index;
    int32_t width;
    int32_t height;
    int32_t type;
    int32_t direction;
    float pos_x;
    float pos_y;
    float num;
    tr_npc_helper_player_t *player = &players[j];

    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    width = batch->npcs.width[index];
    height = batch->npcs.height[index];
    type = batch->npcs.type[index];
    direction = batch->npcs.direction[index];
    pos_x = batch->npcs.position_x[index];
    pos_y = batch->npcs.position_y[index];

    num = tracking_abs_span(player->position_x, player->width, pos_x, width)
        + tracking_abs_span(player->position_y, player->height, pos_y, height);
    num -= (float)player->aggro;
    if (player->npc_type_no_aggro && direction != 0)
        num += 1000.0f;

    if (!(*t) || num < *distance) {
        *t = 1;
        *tank_target = -1;
        *real_dist = tracking_abs_span(player->position_x, player->width, pos_x, width)
            + tracking_abs_span(player->position_y, player->height, pos_y, height);
        *distance = num;
        batch->npcs.target[index] = j;
    }

    (void)type;
    /* tankPet >= 0 needs projectile position and Collision.CanHit. The sim
     * projectile pool has no position fields. Leave tank_target unchanged. */
}

static void set_target_tracking_values(tr_sim_batch_t *batch, size_t env, int32_t slot,
                                       tr_npc_helper_player_t *players,
                                       int32_t player_count,
                                       tr_npc_helper_npc_extra_t *extra,
                                       int face_target, int32_t tank_target)
{
    size_t index;
    int32_t target;
    int32_t width;
    int32_t height;
    int32_t type;
    int32_t direction;
    int32_t direction_y;
    float pos_x;
    float pos_y;
    int boss;
    int collide_x;
    int collide_y;
    int32_t rect_x;
    int32_t rect_y;
    int32_t rect_w;
    int32_t rect_h;

    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    target = batch->npcs.target[index];
    width = batch->npcs.width[index];
    height = batch->npcs.height[index];
    type = batch->npcs.type[index];
    direction = batch->npcs.direction[index];
    direction_y = batch->npcs.direction_y[index];
    pos_x = batch->npcs.position_x[index];
    pos_y = batch->npcs.position_y[index];
    boss = (batch->npcs.flags[index] & TR_NPC_BOSS) != 0;
    collide_x = (batch->npcs.flags[index] & TR_NPC_COLLIDE_X) != 0;
    collide_y = (batch->npcs.flags[index] & TR_NPC_COLLIDE_Y) != 0;

    (void)type;
    (void)tank_target;
    /* tankTarget >= 0 uses Main.projectile hitboxes. The sim projectile pool
     * has no position. The fuzz corpus keeps tank_pet = -1. */

    if (target < 0 || target >= TR_NPC_HELPER_PLAYER_SLOTS)
        target = 0;
    batch->npcs.target[index] = target;
    if (!player_slot_ok(target, player_count)) {
        rect_x = 0;
        rect_y = 0;
        rect_w = 0;
        rect_h = 0;
    } else {
        tr_npc_helper_player_t *player = &players[target];
        rect_x = tr_f32_to_i32(player->position_x);
        rect_y = tr_f32_to_i32(player->position_y);
        rect_w = player->width;
        rect_h = player->height;
        if (player->dead)
            face_target = 0;
        if (player->npc_type_no_aggro && direction != 0)
            face_target = 0;
        if (face_target) {
            int flag = extra->old_target >= 0 && extra->old_target <= 254;
            int num = player->item_animation == 0 && player->aggro < 0;
            int flag2 = !boss;
            if (!(num && flag && flag2)) {
                direction = 1;
                if ((float)(rect_x + rect_w / 2) < pos_x + (float)(width / 2))
                    direction = -1;
                direction_y = 1;
                if ((float)(rect_y + rect_h / 2) < pos_y + (float)(height / 2))
                    direction_y = -1;
            }
        }
    }

    extra->target_rect_x = rect_x;
    extra->target_rect_y = rect_y;
    extra->target_rect_w = rect_w;
    extra->target_rect_h = rect_h;

    if (extra->confused)
        direction *= -1;

    if ((direction != extra->old_direction
         || direction_y != extra->old_direction_y
         || batch->npcs.target[index] != extra->old_target)
        && !collide_x && !collide_y)
        extra->net_update = 1;

    batch->npcs.direction[index] = direction;
    batch->npcs.direction_y[index] = direction_y;
}

void tr_npc_target_closest(tr_sim_batch_t *batch, size_t env, int32_t slot,
                           tr_npc_helper_player_t *players,
                           int32_t player_count,
                           tr_npc_helper_npc_extra_t *extra,
                           int face_target)
{
    float distance = 0.0f;
    float real_dist = 0.0f;
    int t = 0;
    int32_t tank_target = -1;
    int32_t i;
    size_t index;

    if (!batch || !players || !extra || slot < 0 || slot >= TR_MAX_NPCS)
        return;
    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    if (index == SIZE_MAX)
        return;
    if (player_count < 0)
        player_count = 0;
    if (player_count > TR_NPC_HELPER_PLAYER_SLOTS)
        player_count = TR_NPC_HELPER_PLAYER_SLOTS;

    for (i = 0; i < TR_NPC_HELPER_PLAYER_SLOTS; i++) {
        if (i >= player_count)
            break;
        if (players[i].active && !players[i].dead && !players[i].ghost)
            try_tracking_target(batch, env, slot, players,
                                &distance, &real_dist, &t, &tank_target, i);
    }

    (void)real_dist;
    set_target_tracking_values(batch, env, slot, players, player_count, extra,
                               face_target, tank_target);
}

void tr_npc_get_target_data(const tr_sim_batch_t *batch, size_t env, int32_t slot,
                            const tr_npc_helper_player_t *players,
                            int32_t player_count,
                            int ignore_player_tank_pets,
                            tr_npc_aimed_target_t *out)
{
    size_t index;
    int32_t target;
    int32_t type;

    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    if (!batch || !players || slot < 0 || slot >= TR_MAX_NPCS)
        return;
    if (!tr_npc_has_valid_target(batch, env, slot, players, player_count))
        return;

    index = tr_entity_index(batch, (size_t)slot, TR_MAX_NPCS, env);
    if (index == SIZE_MAX)
        return;
    target = batch->npcs.target[index];
    type = batch->npcs.type[index];

    if (tr_npc_uses_new_targetting(type) && tr_npc_has_npc_target(target)) {
        int32_t npc_slot = target - 300;
        size_t npc_index = tr_entity_index(batch, (size_t)npc_slot, TR_MAX_NPCS, env);
        if (npc_index == SIZE_MAX)
            return;
        out->type = TR_NPC_TARGET_NPC;
        out->width = batch->npcs.width[npc_index];
        out->height = batch->npcs.height[npc_index];
        out->position_x = batch->npcs.position_x[npc_index];
        out->position_y = batch->npcs.position_y[npc_index];
        return;
    }

    if (!player_slot_ok(target, player_count))
        return;
    {
        const tr_npc_helper_player_t *player = &players[target];
        out->type = TR_NPC_TARGET_PLAYER;
        out->width = player->width;
        out->height = player->height;
        out->position_x = player->position_x;
        out->position_y = player->position_y;
        if (!ignore_player_tank_pets && player->tank_pet > -1) {
            /* PlayerTankPet needs projectile fields the sim pool does not hold. */
        }
    }
}
