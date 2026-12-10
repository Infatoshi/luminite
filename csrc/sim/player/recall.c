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
#include "terraria/projectile/projectile_ai.h"
#include "terraria/collision_tile.h"
#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"
#include "terraria/world/dust_update.h"
#include "terraria/rotate.h"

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

static int teleportation_potion(tr_tick_sim_t *sim, tr_tick_player_t *p);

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
    if (searched && !spawn_area_valid(sim, floor_x, floor_y))
        return tr_player_spawn_force_clear_area(sim, floor_x, floor_y); /* Player.cs:31230 */
    return TR_TICK_OK;
}

/* Port-only entry for scenario builders (tests/worldgen_scen.c): the
 * position part of Player.Spawn at the world spawn, Player.cs 31104-31117
 * with Spawn_SetPositionAtWorldSpawn Player.cs:31223 (fallStart, velocity,
 * oldPosition), without the rest of Player.Spawn. */
int tr_player_place_at_world_spawn(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = spawn_set_world(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    p->fall_start = (int32_t)(p->position.y / 16.0f);
    p->fall_start2 = p->fall_start;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    p->old_position.x = p->position.x;
    p->old_position.y = p->position.y - 1.0f;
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
    /* StopVanityActions Player.cs:31041. */
    tr_player_stop_vanity_actions(p);
    if (p->who_am_i == sim->world.my_player) {
        if (sim->world.map_time < 5)
            sim->world.map_time = 5;
        /* Player.cs:31053. */
        sim->client.instant_bg_counter = 10;
        find_spawn(sim, p);
        if (p->spawn_x >= 0 && p->spawn_y >= 0) {
            rc = tr_player_check_spawn(sim, p->spawn_x, p->spawn_y);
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
    /* RecallFromItem always has flag == false, so the dead branch runs.
     * PlayerLoader.OnRespawn is a no-op without mods. Player.cs:31094,
     * PlayerLoader.cs:1303. */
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
            /* ForceUpdateBiomes Player.cs:13939: scan, then UpdateBiomes. */
            rc = tr_player_update_biomes_ex(sim, p, 2);
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_update_biomes_tail(p);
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

static void set_nullable_vec2(tr_tick_sim_t *sim, int32_t slot, const char *name,
                              tr_tick_vec2_t *typed, float x, float y)
{
    /* A Nullable<Vector2> player field: the typed copy cannot say "has a
     * value", so the checkpoint value is set directly as well. */
    typed->x = x;
    typed->y = y;
    if (sim->ck && sim->ck->players.objects && slot >= 0 && slot < sim->ck->players.count) {
        tr_ck_value_t *f = tr_ck_obj_field_fast(&sim->ck->players.objects[slot], name);
        if (f && (f->kind == TR_CK_KIND_NULL || f->kind == TR_CK_KIND_VEC2)) {
            f->kind = TR_CK_KIND_VEC2;
            f->u.vec2.x = x;
            f->u.vec2.y = y;
        }
    }
}

static int potion_of_return(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot,
                            const tr_tick_item_t *item)
{
    /* Potion of Return 4870. Player.cs 36037-36058; sounds skipped. */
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
        for (i = 0; i < 70; i++) {
            rc = cyan_dust(sim, p, p->velocity.x * 0.2f, p->velocity.y * 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->who_am_i == sim->world.my_player) {
            /* DoPotionOfReturnTeleportationAndSetTheComebackPoint Player.cs:30994-31006. */
            uint8_t imm;
            int32_t imm_time;
            rc = tr_player_remove_all_grappling_hooks(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
            set_nullable_vec2(sim, slot, "PotionOfReturnOriginalUsePosition",
                              &p->potion_of_return_original_use_position,
                              p->position.x + (float)(p->width / 2),
                              p->position.y + (float)p->height);
            imm = p->immune;
            imm_time = p->immune_time;
            tr_player_stop_vanity_actions(p);
            rc = spawn_recall(sim, slot);
            if (rc != TR_TICK_OK)
                return rc;
            set_nullable_vec2(sim, slot, "PotionOfReturnHomePosition",
                              &p->potion_of_return_home_position,
                              p->position.x + (float)(p->width / 2),
                              p->position.y + (float)p->height);
            p->immune = imm;
            p->immune_time = imm_time;
        }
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

static int conch_arm(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *item,
                     int demon);
static int shellphone_spawn_arm(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *item);

static int gender_change_potion(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *item)
{
    /* Gender Change Potion 2756, Player.cs 36076-36112. */
    if (p->item_time == 0)
        return apply_item_time(p, item);
    if (p->item_time == 2) {
        if (p->who_am_i == sim->world.my_player) {
            /* Male = !Male: the setter always swaps through
             * PlayerVariantID.Sets.AltGenderReference (PlayerVariantID.cs 20). */
            static const int32_t k_alt[12] = { 4, 5, 6, 7, 0, 1, 2, 3, 9, 8, 11, 10 };

            if (p->skin_variant < 0 || p->skin_variant >= 12)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "skinVariant %d Player.cs:36081", (int)p->skin_variant);
            p->skin_variant = k_alt[p->skin_variant];
        }
        if (p->selected_item >= 0 && p->selected_item < TR_PLAYER_INVENTORY
            && p->inventory[p->selected_item].stack > 0)
            p->inventory[p->selected_item].stack--;
        return TR_TICK_OK;
    }
    {
        float num10 = (float)p->item_time_max;
        float num11 = 44.0f;
        float num12 = 3.14159274f * 3.0f;
        tr_tick_vec2_t v3;
        int32_t n;

        num10 = (num10 - (float)p->item_time) / num10;
        v3 = tr_rotated_by(15.0f, 0.0f, (double)(num12 * num10));
        v3.x *= (float)p->direction;
        for (n = 0; n < 2; n++) {
            int32_t type3 = 221;
            float x4;
            float y4;
            int32_t ds = 6000;
            int rc;

            if (n == 1) {
                v3.x *= -1.0f;
                type3 = 219;
            }
            x4 = v3.x;
            y4 = num11 * (1.0f - num10) - num11 + (float)(p->height / 2);
            x4 += p->position.x + (float)(p->width / 2);
            y4 += p->position.y + (float)(p->height / 2);
            rc = tr_npc_dust_new(sim, x4, y4, 0, 0, type3, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                                 &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", x4, y4);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
            if (rc != TR_TICK_OK)
                return rc;
            if (ds >= 0 && ds < 6000)
                tr_world_dust_custom_set_player(sim, ds, p->who_am_i);
        }
    }
    return TR_TICK_OK;
}

int tr_player_item_red_potion(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              tr_tick_item_t *item)
{
    /* Red Potion 678, Player.cs 35811-35894. The caller checked
     * ItemTimeIsZero && itemAnimation > 0 (Player.cs 35783). */
    static const int32_t k_ftw[18] = {
        16, 111, 114, 8, 105, 17, 116, 5, 113, 7, 6, 104, 115, 2, 9, 3, 117, 1
    };
    static const int32_t k_plain[11] = { 20, 22, 23, 24, 30, 31, 32, 33, 35, 36, 68 };
    int32_t k;
    int rc;

    tr_player_item_apply_item_time(item, p);
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (sim->world.get_good_world) {
        for (k = 0; k < 3; k++) {
            int32_t r = tr_rng_next_max(&sim->main_rand, 18, 35817u);

            rc = tr_player_item_add_buff(sim, p, k_ftw[r], 108000);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (k = 0; k < 11; k++) {
        rc = tr_player_item_add_buff(sim, p, k_plain[k], 216000);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_item_check_recall(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                int32_t slot, const tr_tick_item_t *item)
{
    if (recall_item(item->type) && p->item_animation > 0)
        return recall_arm(sim, p, slot, item);
    if (item->type == 2350 && p->item_animation > 0)
        return recall_potion(sim, p, slot, item);
    if (item->type == 4870 && p->item_animation > 0)
        return potion_of_return(sim, p, slot, item);
    if (item->type == 2351 && p->item_animation > 0) {
        /* Player.cs 36062-36074. */
        if (p->item_time == 0)
            return apply_item_time(p, item);
        if (p->item_time == 2) {
            int rc;
            if (sim->world.net_mode == 0) {
                rc = teleportation_potion(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (p->selected_item >= 0 && p->selected_item < TR_PLAYER_INVENTORY
                && p->inventory[p->selected_item].stack > 0)
                p->inventory[p->selected_item].stack--;
        }
        return TR_TICK_OK;
    }
    /* Magic Conch / Shellphone (Ocean), Player.cs 35921-35946; Demon Conch /
     * Shellphone (Underworld), 35948-35972; Shellphone (Spawn), 35974-36006. */
    if ((item->type == 4263 || item->type == 5360) && p->item_animation > 0)
        return conch_arm(sim, p, item, 0);
    if ((item->type == 4819 || item->type == 5361) && p->item_animation > 0)
        return conch_arm(sim, p, item, 1);
    if (item->type == 5359 && p->item_animation > 0)
        return shellphone_spawn_arm(sim, p, item);
    if (item->type == 2756 && p->item_animation > 0)
        return gender_change_potion(sim, p, item);
    return TR_TICK_OK;
}


static float te_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* UnifiedRandom.NextFloat is (float)NextDouble. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

/* Dust.dustWater, Dust.cs 375-404 (Main.waterStyle below maxLiquidTypes;
 * a modded style cannot occur). */
static int32_t te_dust_water(const tr_tick_sim_t *sim)
{
    switch (sim->world.water_style) {
    case 2: return 98;
    case 3: return 99;
    case 4: return 100;
    case 5: return 101;
    case 6: return 102;
    case 7: return 103;
    case 8: return 104;
    case 9: return 105;
    case 10: return 123;
    case 12: return 288;
    default: return 33;
    }
}

/* Dust.NewDustDirect(TopLeft, w, h + 24, type), then the conch rising-
 * column writes. Main.cs 11921-11931 (style 5) / 11940-11948 (style 7).
 * NewDust never leaves a NaN velocity, so NewDustDirect's HasNaNs reset is
 * a no-op. */
static int te_conch_dust(tr_tick_sim_t *sim, int32_t rx, int32_t ry, int32_t rw,
                         int32_t rh, int32_t type)
{
    int32_t ds = 6000;
    float vx, vy;

    TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh + 24, type, 0.0f, 0.0f, 0,
                           0, 0, 0, 0, 1.0f, &ds));
    TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
    vy *= 0.0f;
    vy -= 3.5f;
    vx *= 1.5f;
    TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.8f));
    TR_TRY(tr_npc_dust_set_i32(sim, ds, "alpha", 130));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    return tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.2f);
}

void tr_portal_color(int32_t color_index, uint8_t c[4])
{
    /* PortalHelper.GetPortalColor(colorIndex) PortalHelper.cs 323-338,
     * netMode 0: portal colorIndex % 2 picks the hue; A 66. */
    if (color_index % 2 != 0)
        tr_projectile_hsl_to_rgb(0.52f, 1.0f, 0.6f, &c[0], &c[1], &c[2]);
    else
        tr_projectile_hsl_to_rgb(0.12f, 1.0f, 0.5f, &c[0], &c[1], &c[2]);
    c[3] = 66;
}

static uint8_t te_color_byte(float v)
{
    /* FNA Color(float r, float g, float b, float a): (byte)Clamp(v * 255,
     * 0, 255), truncated. FNA Color.cs 1654-1662. */
    float f = v * 255.0f;

    if (f < 0.0f)
        f = 0.0f;
    if (f > 255.0f)
        f = 255.0f;
    return (uint8_t)f;
}

int tr_pylon_world_dust(tr_tick_sim_t *sim, int32_t tile_style, int32_t rx, int32_t ry,
                        int32_t rw, int32_t rh)
{
    /* TeleportPylonsSystem.SpawnInWorldDust TeleportPylonsSystem.cs 360-416. */
    static const float k_rgb[9][3] = {
        {0.05f, 0.8f, 0.3f}, {0.7f, 0.8f, 0.05f}, {0.5f, 0.3f, 0.7f},
        {0.4f, 0.4f, 0.6f}, {0.2f, 0.2f, 0.95f}, {0.85f, 0.45f, 0.1f},
        {1.0f, 1.0f, 1.2f}, {0.4f, 0.7f, 1.2f}, {0.7f, 0.7f, 0.7f},
    };
    uint8_t b = (uint8_t)tile_style;
    float r = 1.0f, g = 1.0f, bl = 1.0f;
    int32_t ds = 6000;
    float vx, vy;

    if (b < 9) {
        r = k_rgb[b][0];
        g = k_rgb[b][1];
        bl = k_rgb[b][2];
    }
    TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 43, 0.0f, 0.0f, 254,
                           te_color_byte(r), te_color_byte(g), te_color_byte(bl), 255, 0.5f,
                           &ds));
    TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
    vx *= 0.1f;
    vy *= 0.1f;
    vy -= 0.2f;
    return tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
}

int tr_main_teleport_effect(tr_tick_sim_t *sim, int32_t rx, int32_t ry, int32_t rw,
                            int32_t rh, int32_t style, int32_t extra_info, float mult,
                            float other_x, float other_y)
{
    /* Main.TeleportEffect Main.cs 11830-12039. Sounds are skipped on
     * dedServ and draw nothing on a client. */
    int32_t n;
    int32_t i;

    switch (style) {
    case 0:
    case 1:
        /* Main.cs 11833-11864. */
        n = tr_f32_to_i32((float)(rw * rh / 5) * mult);
        for (i = 0; i < n; i++) {
            int32_t ds = 6000;
            float sc;
            TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, style == 0 ? 159 : 164,
                                   0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds));
            sc = (float)tr_rng_next_range(&sim->main_rand, 20, 70, 11838u) * 0.01f;
            if (i < 10)
                sc += 0.25f;
            if (i < 5)
                sc += 0.25f;
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", sc));
        }
        return TR_TICK_OK;
    case 2:
        /* Main.cs 11865-11872. */
        n = tr_f32_to_i32(50.0f * mult);
        for (i = 0; i < n; i++) {
            int32_t ds = 6000;
            /* Color.GhostWhite (248, 248, 255, 255). */
            TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 58, 0.0f, 0.0f, 150,
                                   248, 248, 255, 255, 1.2f, &ds));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f));
        }
        return TR_TICK_OK;
    case 3:
        /* Main.cs 11873-11903. */
        n = tr_f32_to_i32(50.0f * mult);
        for (i = 0; i < n; i++) {
            int32_t ds = 6000;
            int m;
            TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 180, 0.0f, 0.0f, 0, 0,
                                   0, 0, 0, 1.0f, &ds));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            for (m = 0; m < 5; m++) {
                if (tr_rng_next_max(&sim->main_rand, 3, 11880u) == 0)
                    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 0.75f, 0.75f));
            }
            for (m = 0; m < 2; m++) {
                if (tr_rng_next_max(&sim->main_rand, 3, 11884u) == 0) {
                    TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f));
                    TR_TRY(tr_npc_dust_scale_mul(sim, ds, 1.2f));
                }
            }
            if (tr_rng_next_max(&sim->main_rand, 2, 11894u) == 0) {
                float fade = (float)tr_rng_next_range(&sim->main_rand, 75, 100, 11895u) * 0.01f;
                float sc = (float)tr_rng_next_range(&sim->main_rand, 25, 75, 11896u) * 0.01f;
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", fade));
                TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", sc));
            }
            TR_TRY(tr_npc_dust_scale_mul(sim, ds, 0.8f));
        }
        return TR_TICK_OK;
    case 5:
        /* Main.cs 11919-11935. */
        n = tr_f32_to_i32(100.0f * mult);
        for (i = 0; i < n; i++)
            TR_TRY(te_conch_dust(sim, rx, ry, rw, rh, te_dust_water(sim)));
        return TR_TICK_OK;
    case 7:
        /* Main.cs 11937-11952. */
        n = tr_f32_to_i32(50.0f * mult);
        for (i = 0; i < n; i++)
            TR_TRY(te_conch_dust(sim, rx, ry, rw, rh, 35));
        return TR_TICK_OK;
    case 10: {
        /* Main.cs 11963-11996: Inflate(15, 15). */
        float vx, vy;
        rx -= 15;
        ry -= 15;
        rw += 30;
        rh += 30;
        n = tr_f32_to_i32(60.0f * mult);
        vx = other_x - (float)rx;
        vy = other_y - (float)ry;
        for (i = 0; i < n; i++) {
            int32_t ds = 6000;
            int32_t clone;
            float fade_in = 0.4f + te_next_float(sim, 11968u);
            float scale = 0.4f + te_next_float(sim, 11969u);
            uint8_t cr, cg, cb;
            float sc;
            tr_projectile_hsl_to_rgb(0.66f + te_next_float(sim, 11970u) * 0.24f, 1.0f, 0.5f,
                                     &cr, &cg, &cb);
            TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 267, 0.0f, 0.0f, 127,
                                   cr, cg, cb, 255, 1.0f, &ds));
            sc = (float)tr_rng_next_range(&sim->main_rand, 20, 70, 11972u) * 0.01f;
            if (i < 10)
                sc += 0.25f;
            if (i < 5)
                sc += 0.25f;
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", sc));
            if ((float)i < (float)n * 0.8f) {
                float nf = te_next_float(sim, 11980u);
                TR_TRY(tr_npc_dust_add_velocity(sim, ds, vx * 0.1f * nf, vy * 0.1f * nf));
            }
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", scale));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", fade_in));
            if (ds != 6000) {
                TR_TRY(tr_npc_dust_clone(sim, ds, &clone));
                TR_TRY(tr_npc_dust_set_f32(sim, clone, "scale", scale * 0.65f));
                TR_TRY(tr_npc_dust_set_f32(sim, clone, "fadeIn", fade_in * 0.65f));
                TR_TRY(tr_npc_dust_set_color(sim, clone, "color", 255, 255, 255, 255));
            }
        }
        return TR_TICK_OK;
    }
    case 11:
        /* Main.cs 11998-12022. */
        for (i = 0; i < 50; i++) {
            int32_t ds = 6000;
            uint8_t c[4] = {0, 128, 0, 255}; /* Color.Green */
            float px, py, vx, vy;
            switch (tr_rng_next_max(&sim->main_rand, 4, 12000u)) {
            case 0:
            case 1:
                c[0] = 100; c[1] = 255; c[2] = 100;
                break;
            case 2:
                c[0] = 255; c[1] = 255; c[2] = 0; /* Color.Yellow */
                break;
            case 3:
                c[0] = 255; c[1] = 255; c[2] = 255; /* Color.White */
                break;
            }
            /* Utils.NextVector2FromRectangle, Utils.cs 761. */
            px = (float)rx + te_next_float(sim, 12015u) * (float)rw;
            py = (float)ry + te_next_float(sim, 12015u) * (float)rh;
            /* Dust.NewDustPerfect (Dust.cs 98-105): NewDust(pos, 0, 0), then
             * position = pos. */
            TR_TRY(tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                   &ds));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_color(sim, ds, "color", c[0], c[1], c[2], c[3]));
            TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 2.0f, vy * 2.0f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale",
                                       0.8f + te_next_float(sim, 12019u) * 0.6f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f));
        }
        return TR_TICK_OK;
    case 13:
        /* Main.cs 12024-12036. */
        for (i = 0; i < 21; i++) {
            int32_t ds = 6000;
            float px = (float)rx + te_next_float(sim, 12027u) * (float)rw;
            float py = (float)ry + te_next_float(sim, 12027u) * (float)rh;
            int32_t sc = tr_rng_next_range(&sim->main_rand, 1, 3, 12027u);
            TR_TRY(tr_npc_dust_new(sim, px, py, 2, 2, 27, 0.0f, 0.0f, 100, 0, 0, 0, 0,
                                   (float)sc, &ds));
            TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 1.75f, 1.75f));
            if (i % 3 == 0)
                TR_TRY(tr_npc_dust_scale_velocity(sim, ds, 1.5f, 1.5f));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        }
        return TR_TICK_OK;
    case 4: {
        /* Main.cs 11904-11918: dust 263 in the portal's color, A 255. */
        uint8_t c[4];
        tr_portal_color(extra_info, c);
        n = tr_f32_to_i32((float)(rw * rh / 5) * mult);
        for (i = 0; i < n; i++) {
            int32_t ds = 6000;
            TR_TRY(tr_npc_dust_new(sim, (float)rx, (float)ry, rw, rh, 263, 0.0f, 0.0f, 0, 0,
                                   0, 0, 0, 1.0f, &ds));
            TR_TRY(tr_npc_dust_set_color(sim, ds, "color", c[0], c[1], c[2], c[3]));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noLight", 1));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 1.2f));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f));
            TR_TRY(tr_npc_dust_set_color(sim, ds, "color", c[0], c[1], c[2], 255));
        }
        return TR_TICK_OK;
    }
    case 9:
        /* Main.cs 11954-11962: Inflate(15, 15), pylon dust. */
        n = tr_f32_to_i32(100.0f * mult);
        for (i = 0; i < n; i++)
            TR_TRY(tr_pylon_world_dust(sim, extra_info, rx - 15, ry - 15, rw + 30, rh + 30));
        return TR_TICK_OK;
    default:
        /* Styles 6, 8, 12 and others: no case, nothing happens. */
        return TR_TICK_OK;
    }
}

int tr_npc_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, int32_t style,
                    int32_t extra_info)
{
    /* NPC.Teleport NPC.cs 65450-65470; the server's SendData is not
     * simulated. */
    float mult = npc->teleport_time > 0.0f ? 0.3f : 1.0f;
    tr_tick_vec2_t other = npc->position;
    int32_t extra2 = style == 4 ? npc->last_portal_color_index : 0;

    TR_TRY(tr_main_teleport_effect(sim, tr_f32_to_i32(npc->position.x),
                                   tr_f32_to_i32(npc->position.y), npc->width, npc->height,
                                   style, extra2, mult, x, y));
    npc->position.x = x;
    npc->position.y = y;
    if (style == 4) {
        npc->last_portal_color_index = extra_info;
        extra2 = npc->last_portal_color_index;
    }
    TR_TRY(tr_main_teleport_effect(sim, tr_f32_to_i32(npc->position.x),
                                   tr_f32_to_i32(npc->position.y), npc->width, npc->height,
                                   style, extra2, mult, other.x, other.y));
    npc->teleport_time = 1.0f;
    npc->teleport_style = style;
    return TR_TICK_OK;
}

int tr_player_teleport(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y, int32_t style)
{
    return tr_player_teleport_ex(sim, p, x, y, style, 0);
}

int tr_player_teleport_ex(tr_tick_sim_t *sim, tr_tick_player_t *p, float x, float y,
                          int32_t style, int32_t extra_info)
{
    /* Player.Teleport Player.cs 30902-30995. */
    int32_t extra2 = 0;
    float num;
    float num2;
    float dx;
    float dy;
    tr_tick_vec2_t other;
    int32_t i;
    int rc;

    p->funkytown_achievement_check_cooldown = 100;
    p->environment_buff_immunity_timer = 4;
    if (style != 10) {
        rc = tr_player_remove_all_grappling_hooks(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* StopVanityActions. */
    tr_player_stop_vanity_actions(p);
    if (p->shimmering || p->shimmer_wet) {
        p->shimmering = 0;
        p->shimmer_wet = 0;
        p->wet = 0;
        for (i = 0; i < 44; i++) {
            if (p->buff_type[i] == 353) {
                tr_player_del_buff(p, i);
                break;
            }
        }
    }
    /* Player.cs 30917-30923. */
    if (style == 4)
        extra2 = p->last_portal_color_index;
    if (style == 9) {
        p->last_teleport_pylon_style_used = extra_info;
        extra2 = p->last_teleport_pylon_style_used;
    }
    num = 1.0f - p->teleport_time * 0.99f;
    if (num < 0.01f)
        num = 0.01f;
    if (num > 1.0f)
        num = 1.0f;
    other = p->position;
    rc = tr_main_teleport_effect(sim, tr_f32_to_i32(p->position.x),
                                 tr_f32_to_i32(p->position.y), p->width, p->height, style,
                                 extra2, num, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    dx = p->position.x - x;
    dy = p->position.y - y;
    num2 = (float)sqrt((double)(dx * dx + dy * dy));
    rc = tr_player_update_player_position(sim, p->who_am_i);
    if (rc != TR_TICK_OK)
        return rc;
    p->position.x = x;
    p->position.y = y;
    p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    if (p->who_am_i == sim->world.my_player) {
        int flag = 0;
        float sw = (float)sim->world.screen_width;
        float sh = (float)sim->world.screen_height;
        if (num2 < (float)sqrt((double)(sw * sw + sh * sh)) / 2.0f + 100.0f) {
            sim->world.camera_lerp = 0.1f;
            sim->world.camera_lerp_timer = 0;
            sim->world.camera_lerp_time_toggle = style == 1 ? 10 : 0;
            sim->world.camera_game_pad_lerp = 0;
            flag = 1;
        } else {
            /* NPC.ResetNetOffsets NPC.cs:73636. */
            sim->world.npc_off_set_delay_time = 180;
            for (i = 0; i < sim->npc_count && i < 200; i++) {
                sim->npcs[i].net_offset.x *= 0.0f;
                sim->npcs[i].net_offset.y *= 0.0f;
            }
            sim->world.black_fade_in = 255;
            tr_light_clear(sim);
            sim->world.screen_last_position = sim->world.screen_position;
            sim->world.screen_position.x = p->position.x + (float)(p->width / 2)
                - (float)(sim->world.screen_width / 2);
            sim->world.screen_position.y = p->position.y + (float)(p->height / 2)
                - (float)(sim->world.screen_height / 2);
            sim->client.instant_bg_counter = 10;
            /* A dedicated (abort-mode) tape: ForceUpdateBiomes' scene scan
             * (SceneMetrics.ScanAndExportToMain) throws there, and Teleport's
             * catch (Player.cs 30988) drops the rest of the teleport: no
             * biomes, shadows, oldPosition, exit effect or teleportTime.
             * Seen on conch-magic: position, screenPosition, BlackFadeIn and
             * NPC.offSetDelayTime change, nothing after. */
            if (!sim->player_update_full)
                return TR_TICK_OK;
            /* ForceUpdateBiomes Player.cs:13939. */
            rc = tr_player_update_biomes_ex(sim, p, 2);
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_update_biomes_tail(p);
        }
        if (num > 0.1f || !flag || style != 0) {
            if (sim->world.map_time < 5)
                sim->world.map_time = 5;
            sim->world.max_q = 1;
            sim->world.render_now = 1;
        }
    }
    /* Player.cs 30970-30975. */
    if (style == 4) {
        p->last_portal_color_index = extra_info;
        extra2 = p->last_portal_color_index;
        p->portal_physics_flag = 1;
        p->gravity = 0.0f;
    }
    rc = tr_player_update_player_position(sim, p->who_am_i);
    if (rc != TR_TICK_OK)
        return rc;
    p->available_advanced_shadows_count = 0;
    for (i = 0; i < 3; i++)
        update_social_shadow(p);
    p->old_position.x = p->position.x;
    p->old_position.y = p->position.y - 1.0f;
    rc = tr_main_teleport_effect(sim, tr_f32_to_i32(p->position.x),
                                 tr_f32_to_i32(p->position.y), p->width, p->height, style,
                                 extra2, num, other.x, other.y);
    if (rc != TR_TICK_OK)
        return rc;
    p->teleport_time = 1.0f;
    p->teleport_style = style;
    return TR_TICK_OK;
}

static void tp_fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    ctx->up = sim->world.collision_up ? 1 : 0;
    ctx->down = sim->world.collision_down ? 1 : 0;
    ctx->stair = sim->world.collision_stair ? 1 : 0;
    ctx->stair_fall = sim->world.collision_stair_fall ? 1 : 0;
    ctx->sloping = sim->world.collision_sloping ? 1 : 0;
    ctx->honey = sim->world.collision_honey ? 1 : 0;
    ctx->shimmer = sim->world.collision_shimmer ? 1 : 0;
}

static void tp_store_ctx(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1 : 0;
    sim->world.collision_down = ctx->down ? 1 : 0;
    sim->world.collision_stair = ctx->stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx->sloping ? 1 : 0;
    sim->world.collision_honey = ctx->honey ? 1 : 0;
    sim->world.collision_shimmer = ctx->shimmer ? 1 : 0;
}

typedef struct {
    int avoid_lava;
    int avoid_hurt_tiles;
    int avoid_any_liquid;
    int avoid_walls;
    int mostly_solid_floor;
    int32_t max_fall;
    int32_t attempts;
} tp_settings_t;

static int tp_tile_solid_floor(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint16_t t;
    if (!tile_nactive(sim, x, y))
        return 0;
    t = tile_type(sim, x, y);
    return sim->world.tile_solid[t] && !sim->world.tile_solid_top[t];
}

static int tp_tile_collision_clear(tr_collision_ctx_t *ctx, const tr_tick_player_t *p,
                                   tr_vec2_t v, float ox, float oy)
{
    /* Collision.TileCollision(vector - d, d, ...) == d. */
    tr_vec2_t pos;
    tr_vec2_t d;
    tr_vec2_t out;
    d.x = ox;
    d.y = oy;
    pos.x = v.x - ox;
    pos.y = v.y - oy;
    out = tr_collision_tile_collision(ctx, pos, d, p->width, p->height, 0, 0,
                                      (int32_t)p->grav_dir);
    return out.x == d.x && out.y == d.y;
}

static int check_good_tp_spot(tr_tick_sim_t *sim, tr_tick_player_t *p, int *can_spawn,
                              int32_t start_x, int32_t range_x, int32_t start_y,
                              int32_t range_y, const tp_settings_t *st, tr_vec2_t *out)
{
    /* Player.CheckForGoodTeleportationSpot Player.cs 46557-46643. */
    const tr_world_t *w = &sim->ck->world;
    tr_collision_ctx_t ctx;
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3 = 0;
    int32_t num4 = p->width;
    tr_vec2_t v;

    tp_fill_ctx(sim, &ctx);
    v.x = (float)num2 * 16.0f + (float)(-num4 / 2 + 8);
    v.y = (float)num3 * 16.0f + (float)(-p->height);
    while (!*can_spawn && num < st->attempts) {
        int32_t num6;
        int32_t i;
        int32_t j;
        int32_t num7;
        int32_t j2;
        size_t id;
        uint16_t wall;
        num++;
        num2 = start_x + tr_rng_next_max(&sim->main_rand, range_x, 1u);
        num3 = start_y + tr_rng_next_max(&sim->main_rand, range_y, 2u);
        if (num2 < 5) num2 = 5;
        if (num2 > sim->world.max_tiles_x - 5) num2 = sim->world.max_tiles_x - 5;
        if (num3 < 5) num3 = 5;
        if (num3 > sim->world.max_tiles_y - 5) num3 = sim->world.max_tiles_y - 5;
        v.x = (float)num2 * 16.0f + (float)(-num4 / 2 + 8);
        v.y = (float)num3 * 16.0f + (float)(-p->height);
        if (tr_collision_solid_collision(&ctx, v, num4, p->height))
            continue;
        id = tr_tile_id(w, num2, num3);
        wall = w->wall_type[id];
        if ((st->avoid_walls && wall > 0)
            || (wall == 87 && (double)num3 > sim->world.world_surface
                && !sim->world.npc_downed_plant_boss)
            || (wall < 348 && sim->world.wall_dungeon[wall]
                && (double)num3 > sim->world.world_surface && !sim->world.npc_downed_boss3))
            continue;
        num6 = 0;
        while (num6 < st->max_fall) {
            tr_vec2_t vel;
            if (!tile_in_world(sim, num2, num3 + num6))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "CheckForGoodTeleportationSpot tile out of range");
            v.x = (float)num2 * 16.0f + (float)(-num4 / 2 + 8);
            v.y = (float)(num3 + num6) * 16.0f + (float)(-p->height);
            vel.x = p->velocity.x;
            vel.y = p->velocity.y;
            (void)tr_collision_slope_collision(&ctx, v, vel, num4, p->height, p->grav_dir, 0);
            if (!tr_collision_solid_collision(&ctx, v, num4, p->height)) {
                num6++;
                continue;
            }
            if (tile_nactive(sim, num2, num3 + num6)
                && sim->world.tile_solid[tile_type(sim, num2, num3 + num6)])
                break;
            num6++;
        }
        v.y -= 16.0f;
        i = tr_f32_to_i32(v.x) / 16;
        j = tr_f32_to_i32(v.y) / 16;
        num7 = tr_f32_to_i32(v.x + (float)num4 * 0.5f) / 16;
        j2 = tr_f32_to_i32(v.y + (float)p->height) / 16;
        if (st->avoid_any_liquid && tile_liquid(sim, num7, j2) > 0)
            continue;
        if (st->mostly_solid_floor
            && (!tp_tile_solid_floor(sim, num7 - 1, j2) || !tp_tile_solid_floor(sim, num7 + 1, j2)))
            continue;
        {
            uint16_t wl = tile_in_world(sim, i, j) ? w->wall_type[tr_tile_id(w, i, j)] : 0;
            if ((st->avoid_walls && wl > 0)
                || (st->avoid_any_liquid && tr_collision_wet_collision(&ctx, v, num4, p->height))
                || (st->avoid_lava && tr_collision_lava_collision(&ctx, v, num4, p->height))
                || (st->avoid_hurt_tiles
                    && tr_collision_any_hurting_tiles(sim, v.x, v.y, num4, p->height))
                || tr_collision_solid_collision(&ctx, v, num4, p->height)
                || num6 >= st->max_fall - 1)
                continue;
        }
        if (!tp_tile_collision_clear(&ctx, p, v, 16.0f, 0.0f))
            continue;
        if (!tp_tile_collision_clear(&ctx, p, v, -16.0f, 0.0f))
            continue;
        if (!tp_tile_collision_clear(&ctx, p, v, 0.0f, 16.0f))
            continue;
        if (!tp_tile_collision_clear(&ctx, p, v, 0.0f, -16.0f))
            continue;
        *can_spawn = 1;
        num3 += num6;
        break;
    }
    tp_store_ctx(sim, &ctx);
    *out = v;
    return TR_TICK_OK;
}

static int teleportation_potion(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TeleportationPotion Player.cs:46526-46558. */
    tp_settings_t st;
    int can_spawn = 0;
    tr_vec2_t v;
    int rc;

    memset(&st, 0, sizeof(st));
    st.avoid_lava = 1;
    st.avoid_hurt_tiles = 1;
    st.max_fall = 100;
    st.attempts = 1000;
    rc = check_good_tp_spot(sim, p, &can_spawn, 100, sim->world.max_tiles_x - 200, 100,
                            sim->world.max_tiles_y - 200, &st, &v);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_spawn) {
        v.x = p->position.x;
        v.y = p->position.y;
    }
    rc = tr_player_teleport(sim, p, v.x, v.y, 2);
    if (rc != TR_TICK_OK)
        return rc;
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    return TR_TICK_OK;
}

/* TeleportHelpers.TileIsDangerous, TeleportHelpers.cs 92-104. */
static int conch_tile_dangerous(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    size_t id;
    uint16_t wall;

    if (!tile_in_world(sim, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (w->liquid[id].amount > 0 && (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == 1)
        return 1;
    wall = w->wall_type[id];
    if (wall == 87 && (double)y > sim->world.world_surface && !sim->world.npc_downed_plant_boss)
        return 1;
    if (wall < 348 && sim->world.wall_dungeon[wall] && (double)y > sim->world.world_surface
        && !sim->world.npc_downed_boss3)
        return 1;
    return 0;
}

/* WorldGen.SolidOrSlopedTile(Tile), WorldGen.cs 51879-51885. */
static int conch_solid_or_sloped(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint32_t bits;
    uint16_t t;

    if (!tile_in_world(sim, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if ((bits & TR_STATE_ACTIVE) && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t])
        return (bits & TR_STATE_ACTUATED) == 0;
    return 0;
}

/* TeleportHelpers.IsInSolidTilesExtended, TeleportHelpers.cs 106-133. */
static int conch_in_solid(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx, const tr_tick_player_t *p,
                          tr_vec2_t v)
{
    if (tr_collision_lava_collision(ctx, v, p->width, p->height))
        return 1;
    if (tr_collision_any_hurting_tiles(sim, v.x, v.y, p->width, p->height))
        return 1;
    if (tr_collision_solid_collision(ctx, v, p->width, p->height))
        return 1;
    if (!tp_tile_collision_clear(ctx, p, v, 16.0f, 0.0f)
        || !tp_tile_collision_clear(ctx, p, v, -16.0f, 0.0f)
        || !tp_tile_collision_clear(ctx, p, v, 0.0f, 16.0f)
        || !tp_tile_collision_clear(ctx, p, v, 0.0f, -16.0f))
        return 1;
    return 0;
}

/* TeleportHelpers.RequestMagicConchTeleportPosition, TeleportHelpers.cs 7-90.
 * Returns 1 with the landing tile, else 0. */
static int conch_request_position(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx,
                                  const tr_tick_player_t *p, int32_t crawl, int32_t start_x,
                                  int32_t *lx, int32_t *ly)
{
    int32_t px = start_x, py = 50, steps = 0, crawls = 0;
    float vx = (float)p->width * 0.5f, vy = (float)p->height;
    int flag = conch_solid_or_sloped(sim, px, py);

    while (steps < 5000 && crawls < 400) {
        int flag2, flag3;
        tr_vec2_t t;
        steps++;
        if (!tile_in_world(sim, px, py) || !tile_in_world(sim, px, py + 1))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "RequestMagicConchTeleportPosition tile out of range") == TR_TICK_OK ? 0 : -1;
        flag2 = conch_solid_or_sloped(sim, px, py) || tile_liquid(sim, px, py) > 0;
        flag3 = conch_solid_or_sloped(sim, px, py + 1) || tile_liquid(sim, px, py + 1) > 0;
        t.x = (float)(px * 16 + 8) - vx;
        t.y = (float)(py * 16 + 15) - vy;
        if (conch_in_solid(sim, ctx, p, t) || flag2) {
            py += flag ? 1 : -1;
            continue;
        }
        flag = 0;
        t.y = (float)(py * 16 + 15 + 16) - vy;
        if (!conch_in_solid(sim, ctx, p, t) && !flag3 && (double)py < sim->world.world_surface) {
            py += 1;
            continue;
        }
        if (tile_liquid(sim, px, py + 1) > 0 || conch_tile_dangerous(sim, px, py)
            || conch_tile_dangerous(sim, px, py + 1)) {
            px += crawl;
            crawls++;
            continue;
        }
        if (py >= 40)
            break;
        py += 1;
    }
    if (steps == 5000 || crawls >= 400)
        return 0;
    if (!(px >= 40 && py >= 40 && px < sim->world.max_tiles_x - 40
          && py < sim->world.max_tiles_y - 40))
        return 0;
    *lx = px;
    *ly = py;
    return 1;
}

/* Player.MagicConch (Player.cs 46409-46462) and Player.DemonConch (Player.cs 46481-46524)
 * (46478-46521): the teleport (styles 5 and 7) and velocity = 0. */
static int conch_teleport(tr_tick_sim_t *sim, tr_tick_player_t *p, int demon)
{
    float nx = p->position.x, ny = p->position.y;

    if (!demon) {
        tr_collision_ctx_t ctx;
        int flag = p->position.x / 16.0f < (float)(sim->world.max_tiles_x / 2);
        int num4 = flag ? 1 : -1;
        int32_t start = flag ? sim->world.max_tiles_x - 50 : 50, lx = 0, ly = 0;
        int ok;

        tp_fill_ctx(sim, &ctx);
        ok = conch_request_position(sim, &ctx, p, -num4, start, &lx, &ly);
        if (ok < 0)
            return TR_TICK_ERR_STATE;
        if (!ok) {
            start = !flag ? sim->world.max_tiles_x - 50 : 50;
            ok = conch_request_position(sim, &ctx, p, num4, start, &lx, &ly);
            if (ok < 0)
                return TR_TICK_ERR_STATE;
        }
        tp_store_ctx(sim, &ctx);
        if (ok) {
            /* Point.ToWorldCoordinates(8, 16) - (width / 2, height). */
            nx = (float)(lx * 16) + 8.0f - (float)(p->width / 2);
            ny = (float)(ly * 16) + 16.0f - (float)p->height;
        }
        TR_TRY(tr_player_teleport(sim, p, nx, ny, 5));
    } else {
        tp_settings_t st;
        int can_spawn = 0;
        tr_vec2_t v;
        int32_t num = sim->world.max_tiles_x / 2, num2 = 100, num3 = 50;
        int32_t sy = sim->world.max_tiles_y - 200 + 20;

        memset(&st, 0, sizeof(st));
        st.mostly_solid_floor = 1;
        st.avoid_any_liquid = 1;
        st.avoid_lava = 1;
        st.avoid_hurt_tiles = 1;
        st.avoid_walls = 1;
        st.attempts = 1000;
        st.max_fall = 30;
        TR_TRY(check_good_tp_spot(sim, p, &can_spawn, num - num3, num2, sy, 80, &st, &v));
        if (!can_spawn)
            TR_TRY(check_good_tp_spot(sim, p, &can_spawn, num - num2, num3, sy, 80, &st, &v));
        if (!can_spawn)
            TR_TRY(check_good_tp_spot(sim, p, &can_spawn, num + num3, num3, sy, 80, &st, &v));
        if (can_spawn) {
            nx = v.x;
            ny = v.y;
        }
        TR_TRY(tr_player_teleport(sim, p, nx, ny, 7));
    }
    p->velocity.x = 0.0f;
    p->velocity.y = 0.0f;
    return TR_TICK_OK;
}

static int conch_arm(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *item,
                     int demon)
{
    /* Player.cs 35921-35972: two swirl dusts (NewDustPerfect at Bottom plus
     * a rotating offset), then ApplyItemTime or, at half the use time, the
     * conch teleport (netMode 0). */
    float a = (float)p->item_animation * 6.28318548f / 30.0f;
    float c = (float)cos((double)a), sn = (float)sin((double)a);
    float ox = (0.0f * c - 1.0f * sn) * 15.0f;
    float oy = (0.0f * sn + 1.0f * c) * 0.0f;
    int n;

    for (n = 0; n < 2; n++) {
        if (tr_rng_next_max(&sim->main_rand, 3, demon ? 35951u : 35924u) == 0) {
            int32_t ds = 6000;
            float px = p->position.x + (float)(p->width / 2) + ox;
            float py = p->position.y + (float)p->height + oy;
            float vx, vy;
            /* Dust.NewDustPerfect (Dust.cs 98-105). */
            TR_TRY(tr_npc_dust_new(sim, px, py, 0, 0, demon ? 35 : te_dust_water(sim), 0.0f,
                                   0.0f, 0, 0, 0, 0, 0, 1.0f, &ds));
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
            TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
            vy *= 0.0f;
            vy -= 4.5f;
            vx *= 1.5f;
            TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.8f));
            TR_TRY(tr_npc_dust_set_i32(sim, ds, "alpha", 130));
            TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
            TR_TRY(tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.1f));
        }
    }
    if (p->item_time == 0)
        return apply_item_time(p, item);
    if (p->item_time == item->use_time / 2 && sim->world.net_mode == 0)
        return conch_teleport(sim, p, demon);
    return TR_TICK_OK;
}

static int shellphone_spawn_arm(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *item)
{
    /* Player.cs 35974-36006: one sparkle in two, then ApplyItemTime or, at
     * half the use time, Player.Shellphone_Spawn (46461-46476). */
    if (tr_rng_next_max(&sim->main_rand, 2, 35975u) == 0) {
        uint8_t col[3] = {0, 128, 0}; /* Color.Green */
        int32_t ds = 6000;
        float px, py, vx, vy;
        switch (tr_rng_next_max(&sim->main_rand, 4, 35976u)) {
        case 0:
        case 1:
            col[0] = 100; col[1] = 255; col[2] = 100;
            break;
        case 2:
            col[0] = 255; col[1] = 255; col[2] = 0;
            break;
        case 3:
            col[0] = 255; col[1] = 255; col[2] = 255;
            break;
        }
        /* Utils.NextVector2FromRectangle(Hitbox), Utils.cs 761. */
        px = (float)tr_f32_to_i32(p->position.x) + te_next_float(sim, 35991u) * (float)p->width;
        py = (float)tr_f32_to_i32(p->position.y) + te_next_float(sim, 35991u) * (float)p->height;
        TR_TRY(tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "position", px, py));
        TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
        TR_TRY(tr_npc_dust_set_color(sim, ds, "color", col[0], col[1], col[2], 255));
        TR_TRY(tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy));
        TR_TRY(tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 2.0f, vy * 2.0f));
        TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", 0.8f + te_next_float(sim, 35995u) * 0.6f));
    }
    if (p->item_time == 0)
        return apply_item_time(p, item);
    if (p->item_time == item->use_time / 2 && sim->world.net_mode == 0) {
        int32_t fx = sim->world.spawn_tile_x, fy = sim->world.spawn_tile_y;
        (void)spawn_get_world(sim, &fx, &fy);
        if (!spawn_area_valid(sim, fx, fy)) /* Player.Shellphone_Spawn Player.cs:46464-46479 */
            TR_TRY(tr_player_spawn_force_clear_area(sim, fx, fy));
        TR_TRY(tr_player_teleport(sim, p, (float)(fx * 16) + 8.0f - (float)(p->width / 2),
                                  (float)(fy * 16) - (float)p->height, 11));
        p->velocity.x = 0.0f;
        p->velocity.y = 0.0f;
    }
    return TR_TICK_OK;
}
