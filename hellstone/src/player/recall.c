/* Player.ItemCheck recall items (Magic Mirror 50, Cell Phone 3124,
 * Ice Mirror 3199, Shellphone 5358) and Player.Spawn(RecallFromItem).
 *
 * Overlap: player-item-swing owns hellstone/src/player/item_check.c (this
 * file is a minimal ItemCheck that reaches the recall arm). player-death-respawn
 * owns hellstone/src/player/death.c Spawn(ReviveFromDeath); Spawn helpers
 * here are the RecallFromItem context (immuneTime 60).
 *
 * Oracle: Player.cs ItemCheck 35545, ItemCheck_Inner 35553,
 * ItemCheck_StartActualUse 42426, recall arm 35898, Spawn 31022.
 * Dedicated-server netMode 0; Dust.NewDust is culled off-screen before RNG.
 */

#include "terraria/player/player.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200,
    TR_PROJ_SLOTS = 1000
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int recall_item(int32_t type)
{
    /* Player.cs 35898. */
    return type == 50 || type == 3124 || type == 3199 || type == 5358;
}

static int32_t total_use_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime CombinedHooks.cs 239. Default
     * GetWeaponAttackSpeed is 1. */
    int32_t frames;

    frames = it->use_time;
    if (frames < 1)
        frames = 1;
    return frames;
}

static int apply_item_time(tr_tick_player_t *p, const tr_tick_item_t *it)
{
    /* Player.ApplyItemTime / SetItemTime Player.cs 3082 / 3058. */
    int32_t frames;

    frames = total_use_time(it);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

static int recall_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, float vx, float vy,
                       float scale)
{
    /* Dust.NewDust(position, width, height, 15, vx, vy, 150, default, scale). */
    int32_t ds = 6000;
    return tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, 15, vx, vy,
                           150, 0, 0, 0, 0, scale, &ds);
}

static const char *sim_str(const tr_tick_sim_t *sim, int32_t idx, int32_t *len)
{
    if (idx < 0 || idx >= sim->str_n) {
        if (len)
            *len = 0;
        return "";
    }
    if (len)
        *len = sim->str_len[idx];
    if (sim->str_len[idx] <= 0)
        return "";
    return sim->str_buf + sim->str_off[idx];
}

static int str_empty(const tr_tick_sim_t *sim, int32_t idx)
{
    int32_t len = 0;
    (void)sim_str(sim, idx, &len);
    return len <= 0;
}

static int str_eq_idx(const tr_tick_sim_t *sim, int32_t a, int32_t b)
{
    int32_t la = 0;
    int32_t lb = 0;
    const char *sa;
    const char *sb;

    if (a == b)
        return 1;
    sa = sim_str(sim, a, &la);
    sb = sim_str(sim, b, &lb);
    if (la != lb)
        return 0;
    if (la <= 0)
        return 1;
    return memcmp(sa, sb, (size_t)la) == 0;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    if (!sim || !sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    uint32_t bits;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    bits = sim->ck->world.state[id].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    return sim->ck->world.tile_type[id];
}

static uint8_t tile_liquid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    size_t id;
    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y);
    return sim->ck->world.liquid[id].amount;
}

static int spawn_area_valid(const tr_tick_sim_t *sim, int32_t floor_x, int32_t floor_y)
{
    int32_t i;
    int32_t j;
    uint16_t t;

    /* Player.Spawn_IsAreaAValidWorldSpawn Player.cs:31272. */
    for (i = floor_x - 1; i < floor_x + 2; i++) {
        for (j = floor_y - 3; j < floor_y; j++) {
            if (!tile_in_world(sim, i, j))
                continue;
            if (tile_nactive(sim, i, j)) {
                t = tile_type(sim, i, j);
                if (tr_tile_sets_main_tile_solid(t) && !tr_tile_sets_main_tile_solid_top(t))
                    return 0;
            }
            if (tile_liquid(sim, i, j) > 0)
                return 0;
        }
    }
    return 1;
}

static int32_t spawn_descend(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    uint16_t t;
    int flag;

    /* Player.Spawn_DescendFromDefaultSpace Player.cs:31233. */
    for (i = 0; i < 50; i++) {
        flag = 0;
        for (j = -1; j <= 1; j++) {
            if (!tile_in_world(sim, x + j, y + i))
                continue;
            if (tile_nactive(sim, x + j, y + i)) {
                t = tile_type(sim, x + j, y + i);
                if (tr_tile_sets_main_tile_solid(t) || !tr_tile_sets_main_tile_solid_top(t)) {
                    flag = 1;
                    break;
                }
            }
        }
        if (flag) {
            y += i;
            break;
        }
    }
    return y;
}

static void spawn_set_position(tr_tick_player_t *p, int32_t floor_x, int32_t floor_y)
{
    /* Player.Spawn_SetPosition Player.cs:31289. */
    p->position.x = (float)(floor_x * 16 + 8 - p->width / 2);
    p->position.y = (float)(floor_y * 16 - p->height);
}

static int spawn_get_world(tr_tick_sim_t *sim, int32_t *floor_x, int32_t *floor_y)
{
    int32_t spawn_tile_x = sim->world.spawn_tile_x;
    int32_t num = sim->world.spawn_tile_y;
    int flag;
    int32_t i;

    /* Player.Spawn_GetPositionAtWorldSpawn Player.cs:31182. */
    if (!spawn_area_valid(sim, spawn_tile_x, num)) {
        flag = 0;
        for (i = 0; i < 30; i++) {
            if (spawn_area_valid(sim, spawn_tile_x, num - i)) {
                num -= i;
                flag = 1;
                break;
            }
        }
        if (!flag) {
            for (i = 0; i < 30; i++) {
                if (spawn_area_valid(sim, spawn_tile_x, num - i)) {
                    num -= i;
                    flag = 1;
                    break;
                }
            }
        }
        if (flag) {
            *floor_x = spawn_tile_x;
            *floor_y = num;
            return 1;
        }
        return 0;
    }
    num = spawn_descend(sim, spawn_tile_x, num);
    *floor_x = spawn_tile_x;
    *floor_y = num;
    return 0;
}

static int spawn_set_world(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t floor_x;
    int32_t floor_y;
    int searched;

    /* Player.Spawn_SetPositionAtWorldSpawn Player.cs:31223. */
    floor_x = sim->world.spawn_tile_x;
    floor_y = sim->world.spawn_tile_y;
    searched = spawn_get_world(sim, &floor_x, &floor_y);
    spawn_set_position(p, floor_x, floor_y);
    if (searched && !spawn_area_valid(sim, floor_x, floor_y)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Spawn_ForceClearArea Player.cs:31230");
    }
    return TR_TICK_OK;
}

static void find_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.FindSpawn Player.cs:45005. */
    for (i = 0; i < 200; i++) {
        if (str_empty(sim, p->sp_n[i])) {
            p->spawn_x = -1;
            p->spawn_y = -1;
            break;
        }
        if (str_eq_idx(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            p->spawn_x = p->sp_x[i];
            p->spawn_y = p->sp_y[i];
            break;
        }
    }
}

static int check_spawn(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint16_t t;
    size_t id;
    int active;

    /* Player.CheckSpawn_Internal Player.cs:44973. */
    if (x < 10 || x > sim->world.max_tiles_x - 10 || y < 10
        || y > sim->world.max_tiles_x - 10)
        return 0;
    if (!tile_in_world(sim, x, y - 1))
        return 0;
    id = tr_tile_id(&sim->ck->world, x, y - 1);
    active = (sim->ck->world.state[id].bits & TR_STATE_ACTIVE) != 0;
    t = sim->ck->world.tile_type[id];
    if (!active || !tr_tile_sets_is_valid_spawn_point(t))
        return 0;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED CheckSpawn bed Player.cs:44984");
}

static void update_social_shadow(tr_tick_player_t *p)
{
    /* Player.UpdateSocialShadow Player.cs:13842. */
    p->shadow_direction[2] = p->shadow_direction[1];
    p->shadow_direction[1] = p->shadow_direction[0];
    p->shadow_direction[0] = p->direction;
    p->shadow_count++;
    if (p->shadow_count == 1) {
        p->shadow_pos[2] = p->shadow_pos[1];
        p->shadow_rotation[2] = p->shadow_rotation[1];
        p->shadow_origin[2] = p->shadow_origin[1];
    } else if (p->shadow_count == 2) {
        p->shadow_pos[1] = p->shadow_pos[0];
        p->shadow_rotation[1] = p->shadow_rotation[0];
        p->shadow_origin[1] = p->shadow_origin[0];
    } else if (p->shadow_count >= 3) {
        p->shadow_count = 0;
        p->shadow_pos[0] = p->position;
        p->shadow_pos[0].y += p->gfx_off_y;
        p->shadow_rotation[0] = p->full_rotation;
        p->shadow_origin[0] = p->full_rotation_origin;
    }
}

static int rabbit_reset(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t df;

    /* RabbitOrderFrameHelper.Reset Player.cs:143. ChangeToAIState(0) then
     * Update AIState_Idle: Next(1,4) and Next(180,3600). Player.cs:124. */
    p->rabbit_order_frame.ai_state = 0;
    p->rabbit_order_frame.frame_counter = 0;
    (void)tr_rng_next_range(&sim->main_rand, 1, 4, 124u);
    (void)tr_rng_next_range(&sim->main_rand, 180, 3600, 124u);
    df = p->rabbit_order_frame.display_frame;
    if (df < 0)
        df = 0;
    if (df > 0)
        df = 0;
    p->rabbit_order_frame.display_frame = df;
    p->rabbit_order_frame.frame_counter++;
    return TR_TICK_OK;
}

static int spawn_recall(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t i;
    tr_tick_vec2_t value;
    float dist;
    float reach;
    float lim;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.Spawn(RecallFromItem) Player.cs:31022. */
    p->creative_interface = 0;
    p->funkytown_achievement_check_cooldown = 100;
    if (p->sitting.is_sitting || p->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Spawn StopVanityActions Player.cs:31041");
    }
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    if (p->who_am_i == sim->world.my_player) {
        if (sim->world.map_time < 5)
            sim->world.map_time = 5;
        /* Player.cs:31053. */
        sim->client.instant_bg_counter = 10;
        find_spawn(sim, p);
        if (p->spawn_x >= 0 && p->spawn_y >= 0) {
            rc = check_spawn(sim, p->spawn_x, p->spawn_y);
            if (rc != 0)
                return rc;
            p->spawn_x = -1;
            p->spawn_y = -1;
        } else {
            /* CheckSpawn(-1,-1) is false; SpawnX stays -1. Player.cs:31051. */
            p->spawn_x = -1;
            p->spawn_y = -1;
        }
        sim->world.max_q = 1;
        sim->world.npc_off_set_delay_time = 180;
        for (i = 0; i < sim->npc_count && i < 200; i++) {
            sim->npcs[i].net_offset.x = 0.0f;
            sim->npcs[i].net_offset.y = 0.0f;
        }
    }
    p->head_position.x = 0.0f;
    p->head_position.y = 0.0f;
    p->body_position.x = 0.0f;
    p->body_position.y = 0.0f;
    p->leg_position.x = 0.0f;
    p->leg_position.y = 0.0f;
    p->head_rotation = 0.0f;
    p->body_rotation = 0.0f;
    p->leg_rotation = 0.0f;
    rc = rabbit_reset(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    p->lava_time = p->lava_max;
    if (p->stat_life <= 0) {
        int32_t num = p->stat_life_max2 / 2;
        p->stat_life = 100;
        if (num > p->stat_life)
            p->stat_life = num;
        p->breath = p->breath_max;
        if (p->spawn_max) {
            p->stat_life = p->stat_life_max2;
            p->stat_mana = p->stat_mana_max2;
        }
    }
    p->immune = 1;
    if (p->dead)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Spawn OnRespawn Player.cs:31088");
    p->dead = 0;
    p->immune_time = 0;
    p->active = 1;
    value = p->position;
    if (p->spawn_x >= 0 && p->spawn_y >= 0)
        spawn_set_position(p, p->spawn_x, p->spawn_y);
    else {
        rc = spawn_set_world(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    p->wet = 0;
    p->wet_count = 0;
    p->lava_wet = 0;
    p->fall_start = (int32_t)(p->position.y / 16.0f);
    p->fall_start2 = p->fall_start;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->available_advanced_shadows_count = 0;
    for (i = 0; i < 3; i++)
        update_social_shadow(p);
    p->old_position.x = p->position.x;
    p->old_position.y = p->position.y - 1.0f;
    sim->player_talk_npc[slot] = -1;
    if (p->who_am_i == sim->world.my_player)
        sim->world.npc_chat_corner_item = 0;
    if (p->pvp_death) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Spawn pvpDeath Player.cs:31123");
    }
    /* RecallFromItem is not ReviveFromDeath. Player.cs:31132. */
    p->immune_time = 60;
    if (p->immune_time > 0 && !p->hostile)
        p->immune_no_blink = 1;
    if (p->who_am_i == sim->world.my_player) {
        float dx = value.x - p->position.x;
        float dy = value.y - p->position.y;
        dist = dx * dx + dy * dy;
        reach = (float)sim->world.screen_width * (float)sim->world.screen_width
            + (float)sim->world.screen_height * (float)sim->world.screen_height;
        lim = sqrtf(reach) * 0.5f + 100.0f;
        if (dist < lim * lim) {
            /* Main.SetCameraLerp(0.1f, 0) Main.cs:2886. */
            sim->world.camera_lerp = 0.1f;
            sim->world.camera_lerp_timer = 0;
            sim->world.camera_lerp_time_toggle = 0;
            sim->world.camera_game_pad_lerp = 0;
        } else {
            sim->world.black_fade_in = 255;
            tr_light_clear(sim);
            sim->client.instant_bg_counter = 10;
            sim->world.screen_last_position = sim->world.screen_position;
            sim->world.render_now = 1;
            sim->world.screen_position.x = p->position.x
                + (float)(p->width / 2) - (float)(sim->world.screen_width / 2);
            sim->world.screen_position.y = p->position.y
                + (float)(p->height / 2) - (float)(sim->world.screen_height / 2);
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Spawn ForceUpdateBiomes Player.cs:31161");
        }
    }
    /* UpdateGraveyard(now: true) Player.cs:31168 / 13917, with the last
     * exported SceneMetrics.GraveyardTileCount (src/player/biomes.c). */
    tr_player_update_graveyard_now(sim, p);
    if (p->who_am_i == sim->world.my_player && p->difficulty == 3) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Spawn AutoFinchStaff Player.cs:31169");
    }
    return TR_TICK_OK;
}

static int recall_arm(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                      const tr_tick_item_t *item)
{
    int rc;
    int32_t i;

    /* Player.cs 35898. */
    if (tr_rng_next_max(&sim->main_rand, 2, 35899u) == 0) {
        rc = recall_dust(sim, p, 0.0f, 0.0f, 1.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->item_time == 0) {
        rc = apply_item_time(p, item);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->item_time == p->item_time_max / 2) {
        for (i = 0; i < 70; i++) {
            rc = recall_dust(sim, p, p->velocity.x * 0.5f, p->velocity.y * 0.5f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_player_remove_all_grappling_hooks(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_recall(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
        for (i = 0; i < 70; i++) {
            rc = recall_dust(sim, p, 0.0f, 0.0f, 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int cyan_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, float vx, float vy)
{
    /* Dust.NewDust(position, width, height, 15, vx, vy, 150, Color.Cyan, 1.2f)
     * then velocity *= 0.5f. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width, p->height, 15, vx, vy,
                             150, 0, 255, 255, 255, 1.2f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
}

static int recall_potion(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                         const tr_tick_item_t *item)
{
    /* Recall Potion 2350. Player.cs 36009-36034; sounds skipped on dedServ. */
    int rc;
    int32_t i;

    if (p->item_time == 0) {
        rc = apply_item_time(p, item);
        if (rc != TR_TICK_OK)
            return rc;
        for (i = 0; i < 10; i++) {
            rc = cyan_dust(sim, p, p->velocity.x * 0.2f, p->velocity.y * 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->item_time == 20) {
        uint8_t imm;
        int32_t imm_time;
        for (i = 0; i < 70; i++) {
            rc = cyan_dust(sim, p, p->velocity.x * 0.2f, p->velocity.y * 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_player_remove_all_grappling_hooks(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        imm = p->immune;
        imm_time = p->immune_time;
        rc = spawn_recall(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
        p->immune = imm;
        p->immune_time = imm_time;
        for (i = 0; i < 70; i++) {
            rc = cyan_dust(sim, p, 0.0f, 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->selected_item >= 0 && p->selected_item < TR_PLAYER_INVENTORY
            && p->inventory[p->selected_item].stack > 0)
            p->inventory[p->selected_item].stack--;
    }
    return TR_TICK_OK;
}

int tr_player_item_check_recall(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                int32_t slot, const tr_tick_item_t *item)
{
    if (recall_item(item->type) && p->item_animation > 0)
        return recall_arm(sim, p, slot, item);
    if (item->type == 678)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED type 678 Player.cs:35811");
    if (item->type == 2350 && p->item_animation > 0)
        return recall_potion(sim, p, slot, item);
    if (item->type == 4263 || item->type == 5360 || item->type == 4819
        || item->type == 5361 || item->type == 5359
        || item->type == 4870 || item->type == 2351 || item->type == 2756)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED conch/potion recall Player.cs:35918");
    return TR_TICK_OK;
}

