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

static int cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int item_not_same(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.IsNotTheSameAs Item.cs 50709. */
    if (a->net_id == b->net_id && a->stack == b->stack)
        return a->prefix != b->prefix ? 1 : 0;
    return 1;
}

static int recall_item(int32_t type)
{
    /* Player.cs 35898. */
    return type == 50 || type == 3124 || type == 3199 || type == 5358;
}

static int32_t total_animation_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalAnimationTime CombinedHooks.cs 265 with
     * TotalUseSpeedMultiplier 1. */
    int32_t use_time;
    int32_t use_anim;
    int32_t multiplied;
    int32_t relative;
    float result;

    use_time = it->use_time;
    use_anim = it->use_animation;
    if (use_time < 1)
        use_time = 1;
    if (use_anim < 1)
        use_anim = 1;
    multiplied = use_time;
    if (multiplied < 1)
        multiplied = 1;
    relative = multiplied * use_anim / use_time;
    if (relative < 1)
        relative = 1;
    result = (float)relative / (float)use_anim;
    use_anim = tr_f32_to_i32((float)it->use_animation * result);
    if (use_anim < 1)
        use_anim = 1;
    return use_anim;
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

static int can_auto_reuse(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_item_t *it, int *out)
{
    /* Player.CanAutoReuseItem Player.cs 43267. */
    *out = 0;
    if (it->auto_reuse) {
        *out = 1;
        return TR_TICK_OK;
    }
    if (p->auto_reuse_glove)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanAutoReuseItem glove Player.cs:43276");
    if (p->auto_reuse_all_weapons && it->damage > 0
        && (!it->channel || !p->channel))
        *out = 1;
    return TR_TICK_OK;
}

static int check_can_use(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. */
    *out = 0;
    if (item_is_air(it))
        return TR_TICK_OK;
    if (it->type == 3335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse 3335 Player.cs:42669");
    if (p->pulley && it->fishing_pole > 0)
        return TR_TICK_OK;
    if (p->pulley && tr_item_sets_is_akite(it->type))
        return TR_TICK_OK;
    if (p->no_items)
        return TR_TICK_OK;
    if (it->mana > 0 && p->silence)
        return TR_TICK_OK;
    if (it->potion && p->potion_delay > 0)
        return TR_TICK_OK;
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse shoot Player.cs:42749");
    *out = 1;
    return TR_TICK_OK;
}

static int start_actual_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t i;
    int32_t frames;

    /* Player.ItemCheck_StartActualUse Player.cs 42426. */
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        p->tool_time = 1;
    if (p->grappling[0] > -1) {
        p->pulley = 0;
        p->pulley_dir = 1;
    }
    if (p->grappling[0] > -1
        || tr_item_defaults_use_turn_on_animation_start((uint32_t)it->type)) {
        if (p->control_right)
            p->direction = 1;
        else if (p->control_left)
            p->direction = -1;
    }
    if (it->channel) {
        p->channel = 1;
        p->channel_shot_cache.projectile_type_expected = it->shoot;
    }
    p->attack_cd = 0;
    if (sim->world.my_player == p->who_am_i) {
        for (i = 0; i < TR_NPC_SLOTS; i++)
            p->melee_npc_hit_cooldown[i] = 0;
    }
    if (it->create_tile >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation tile Player.cs:3131");
    if (it->create_wall >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation wall Player.cs:3133");
    frames = total_animation_time(it);
    p->item_animation = frames;
    p->item_animation_max = frames;
    p->reuse_delay = it->reuse_delay;
    /* UseSound PlaySound is culled under Main.dedServ SoundEngine.cs 87. */
    return TR_TICK_OK;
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

static int dust_new_dust_culled(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    float num;
    float left;
    float top;
    float right;
    float bottom;
    float px;
    float py;

    /* Dust.NewDust Dust.cs:144. netMode 2 returns before RNG. netMode 0
     * still culls off-screen without further draws. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = 400.0f * (1.0f - sim->world.dust_d_count);
    left = sim->world.screen_position.x - num;
    top = sim->world.screen_position.y - num;
    right = left + (float)sim->world.screen_width + num * 2.0f;
    bottom = top + (float)sim->world.screen_height + num * 2.0f;
    px = p->position.x;
    py = p->position.y;
    if (px + 10.0f <= left || px >= right || py + 10.0f <= top || py >= bottom)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Dust.NewDust on-screen Dust.cs:168");
}

static int remove_all_grappling_hooks(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;
    int32_t n;

    /* Player.RemoveAllGrapplingHooks Player.cs:27148. */
    if (p->black_listed_tile_coords_for_grappling > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ClearGrapplingBlacklist Player.cs:27150");
    p->grappling[0] = -1;
    p->grap_count = 0;
    n = sim->projectile_count;
    if (n > TR_PROJ_SLOTS)
        n = TR_PROJ_SLOTS;
    for (i = 0; i < n; i++) {
        if (sim->projectiles[i].active
            && sim->projectiles[i].owner == p->who_am_i
            && sim->projectiles[i].ai_style == 7)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED RemoveAllGrapplingHooks Kill Player.cs:27155");
    }
    return TR_TICK_OK;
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
    /* UpdateGraveyard(now: true) Player.cs:31168 / 13917. GraveyardTileCount
     * is schema-skipped and restores at 0, so lerpValue is 0. */
    p->grave_immediate_time = 30;
    if (p->grave_immediate_time > 0) {
        p->grave_immediate_time--;
        sim->world.graveyard_visual_intensity = 0.0f;
    }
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
        rc = dust_new_dust_culled(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->item_time == 0) {
        rc = apply_item_time(p, item);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->item_time == p->item_time_max / 2) {
        for (i = 0; i < 70; i++) {
            rc = dust_new_dust_culled(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = remove_all_grappling_hooks(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        rc = spawn_recall(sim, slot);
        if (rc != TR_TICK_OK)
            return rc;
        for (i = 0; i < 70; i++) {
            rc = dust_new_dust_culled(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int owner_only_code(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           const tr_tick_item_t *it)
{
    float vx;
    float vy;
    float dx;
    float dy;
    float dist;
    float denom;

    /* ItemCheck_OwnerOnlyCode Player.cs 36234. Recall items do not shoot. */
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_Shoot Player.cs:36292");
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (it->type == 509 || it->type == 510 || it->type == 849 || it->type == 850
        || it->type == 851 || it->type == 3612 || it->type == 3620
        || it->type == 3625)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseWiringTools Player.cs:39046");
    if (it->type == 4049)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseLawnMower Player.cs:39213");
    vx = p->position.x + (float)p->width * 0.5f;
    vy = p->position.y + (float)p->height * 0.5f;
    dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
    dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
    dist = (float)sqrt((double)dx * (double)dx + (double)dy * (double)dy);
    denom = (float)sim->world.screen_height / 1.0f;
    dist /= denom / 2.0f;
    if (dist > 1.0f)
        dist = 1.0f;
    p->music_dist = dist;
    if (p->item_animation > 0 && p->item_time == 0
        && (it->type == 508 || it->type == 507))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlayInstruments harp Player.cs:38860");
    if ((it->type >= 205 && it->type <= 207) || it->type == 1128
        || it->type == 3031 || it->type == 3032 || it->type == 4820
        || it->type == 4872 || it->type == 5302 || it->type == 5303
        || it->type == 5304 || it->type == 5364)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseBuckets Player.cs:38698");
    if (!p->channel)
        p->tool_time = p->item_time;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED channel toolTime Player.cs:36306");
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseMiningTools Player.cs:38092");
    if (it->type == 1326 || it->type == 5335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseTeleportRod Player.cs:38011");
    if (it->create_tile >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing createTile Player.cs:32716");
    if (it->make_npc > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ReleaseCritter Player.cs:36332");
    if (((it->damage < 0 || it->type <= 0 || it->no_melee)
         && it->type != 1450 && !tr_item_sets_catching_tool(it->type)
         && it->type != 3542 && it->type != 3779)
        || p->item_animation <= 0)
        return TR_TICK_OK;
    /* GetMeleeHitbox is local math under dedServ. EmitUseVisuals is a no-op
     * for recall types. damage > 0 is the melee-hit arm. */
    if (it->type == 989)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED EmitUseVisuals 989 Player.cs:37312");
    if (it->damage > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MeleeHitNPCs Player.cs:36820");
    return TR_TICK_OK;
}

static int item_check_inner(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot)
{
    tr_tick_item_t *item;
    int can_use;
    int rc;
    int auto_reuse;

    if (cced(p)) {
        p->channel = 0;
        p->item_animation = 0;
        p->item_animation_max = 0;
        return TR_TICK_OK;
    }
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:35562");
    item = &p->inventory[p->selected_item];
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter mount Player.cs:2241");
    if (p->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter stool Player.cs:2244");
    if (item->fishing_pole > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED fishing cursor icon Player.cs:35571");
    if (item->type == 779 || item->type == 5134)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ammo cursor icon Player.cs:35580");

    /* DecrementItemAnimation Player.cs 35744. TML order. */
    if (p->item_animation > 0)
        p->item_animation--;
    /* DecrementItemTime Player.cs 35756. */
    if (p->item_time > 0) {
        p->item_time--;
        if (p->item_time == 0 && p->who_am_i == sim->world.my_player
            && !p->just_dropped_an_item) {
            if (item->type == 65 || item->type == 724 || item->type == 989
                || item->type == 1226)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitMaxManaEffect Player.cs:35762");
        }
    }

    if (p->item_animation == 0 && p->reuse_delay == 0
        && (!p->control_use_item || p->select_item_on_next_use))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SmartSelectLookup Player.cs:35653");
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_HandleMount Player.cs:43294");
    rc = can_auto_reuse(sim, p, item, &auto_reuse);
    if (rc != TR_TICK_OK)
        return rc;
    if (auto_reuse)
        p->release_use_item = 1;
    if (item->fishing_pole > 0 || tr_item_sets_is_akite(item->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HackHoldStyles Player.cs:43210");
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyReuseDelay Player.cs:35778");
    if (p->item_animation == 0 && p->alt_function_use == 2)
        p->alt_function_use = 0;
    if (p->grav_dir == -1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED golf club gravDir Player.cs:35685");
    if (p->control_use_item && p->release_use_item && p->item_animation == 0
        && item->use_style != 0) {
        if (p->alt_function_use == 1)
            p->alt_function_use = 2;
        if (item->shoot == 0)
            p->item_rotation = 0.0f;
        rc = check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->potion && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPotionDelay Player.cs:35697");
        if (item->mana > 0 && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED item mana buff Player.cs:35699");
        if (item->shoot > 0
            && tr_proj_sets_minion_targetting_feature(item->shoot)
            && p->alt_function_use == 2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED minion targeting Player.cs:35702");
        if (item->buff_type != 0 && item->buff_time != 0
            && item->mana <= 0 && item->shoot <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPetBuffs Player.cs:43450");
        if (p->who_am_i == sim->world.my_player && p->grav_dir == 1.0f
            && item->mount_type != -1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mount.SetMount Player.cs:35706");
        if (item->shoot >= 0
            && (tr_proj_sets_light_pet(item->shoot)
                || tr_proj_sets_main_proj_pet(item->shoot)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED FreeUpPetsAndMinions Player.cs:35709");
        if (can_use) {
            rc = start_actual_use(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!p->control_use_item)
        p->channel = 0;
    p->composite_front_arm.enabled = 0;
    p->composite_back_arm.enabled = 0;
    if (p->item_animation > 0) {
        if (item->mana > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyManaRegenDelay Player.cs:35727");
        if (sim->world.ded_serv) {
            p->item_height = item->height;
            p->item_width = item->width;
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED GetDrawHitbox client Player.cs:35735");
        }
    }
    p->release_use_item = p->control_use_item ? 0 : 1;
    /* ItemCheck_ApplyUseStyle_Inner returns immediately under Main.dedServ
     * Player.cs:41824, including useStyle 4. */
    if (p->item_animation > 0) {
        if (!sim->world.ded_serv)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyUseStyle client Player.cs:41822");
    } else if (p->is_petting_animal) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyHoldStyle petting Player.cs:41487");
    }
    if (!p->just_dropped_an_item) {
        if (tr_item_sets_torches(item->type)
            || tr_item_sets_water_torches(item->type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitHeldItemLight torch Player.cs:41167");
        if (tr_item_sets_is_food(item->type) && p->item_animation >= 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitFoodParticles Player.cs:36397");
        rc = owner_only_code(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->hair_dye >= 0 && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED hairDye Player.cs:35789");
        if ((item->heal_life > 0 || item->heal_mana > 0)
            && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED heal item Player.cs:35797");
        if (item->buff_type > 0 && p->item_time == 0 && p->item_animation > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED buff item Player.cs:35804");
        if (item->type == 678)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED type 678 Player.cs:35811");
        if (recall_item(item->type) && p->item_animation > 0) {
            rc = recall_arm(sim, p, slot, item);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (item->type == 4263 || item->type == 5360
                   || item->type == 4819 || item->type == 5361
                   || item->type == 5359 || item->type == 2350
                   || item->type == 4870 || item->type == 2351
                   || item->type == 2756) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED conch/potion recall Player.cs:35918");
        }
        if (p->who_am_i == sim->world.my_player) {
            if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                || (!item_is_air(item)
                    && item_not_same(item, &p->last_visualized_selected_item)))
                p->last_visualized_selected_item = *item;
        } else {
            p->last_visualized_selected_item = *item;
        }
        if (item->consumable)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED consumable stack Player.cs:36142");
        if (item->stack <= 0 && p->item_animation == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED empty inventory slot Player.cs:36185");
        if (p->selected_item == 58 && p->item_animation != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mouseItem clone Player.cs:36188");
    }
    if (p->item_animation == 0)
        p->just_dropped_an_item = 0;
    return TR_TICK_OK;
}

int tr_tick_player_item_check(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.ItemCheck Player.cs 35545. PlayerLoader.PreItemCheck is true. */
    return item_check_inner(sim, p, slot);
}
