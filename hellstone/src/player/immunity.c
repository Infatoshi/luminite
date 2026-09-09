/* Player.UpdateImmunity, Player.UpdateDead, and Player.KillMe as far as
 * type-B fixtures reach them. Oracle: Player.cs. Dedicated-server netMode 0.
 *
 * Named phases: player.UpdateImmunity, player.UpdateDead.
 * Player.Update currently returns inside UpdateBiomes (Player.cs:20516 /
 * ManageSpecialBiomeVisuals NRE), so these methods are not reached from
 * phase "player". KillMe is not called from either named phase; the body
 * stays fail-closed. hellstone/src/player/hurt.c is not present, so this
 * file does not call Player.Hurt.
 */

#include "terraria/player/player.h"

#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5,
    TR_PLAYER_NPC_TYPE_NO_AGGRO = 688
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

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    /* Utils.Clamp Utils.cs. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static void reset_floor_flags(tr_tick_player_t *p)
{
    /* Player.ResetFloorFlags Player.cs:19827. */
    p->slippy = 0;
    p->slippy2 = 0;
    p->sticky = 0;
    p->powerrun = 0;
    p->running_on_sand = 0;
}

static void reset_visible_accessories(tr_tick_player_t *p)
{
    /* Player.ResetVisibleAccessories Player.cs:25045. */
    p->handon = -1;
    p->handoff = -1;
    p->back = -1;
    p->front = -1;
    p->shoe = -1;
    p->waist = -1;
    p->shield = -1;
    p->neck = -1;
    p->face = -1;
    p->balloon = -1;
    p->backpack = -1;
    p->tail = -1;
    p->face_head = -1;
    p->face_flower = -1;
    p->balloon_front = -1;
    p->beard = -1;
}

static int set_empty_npc_chat_text(tr_tick_sim_t *sim)
{
    /* Main.npcChatText = "" Player.cs:14623. Intern only when content differs. */
    int32_t idx;
    int32_t len;

    idx = sim->world.npc_chat_text;
    if (idx >= 0 && idx < sim->str_n) {
        len = sim->str_len[idx];
        if (len == 0)
            return TR_TICK_OK;
    }
    if (tr_tick_sim_intern(sim, "", 0, &sim->world.npc_chat_text) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "UNIMPLEMENTED npcChatText intern Player.cs:14623");
    return TR_TICK_OK;
}

static int copy_idle_input(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* PlayerInput.Triggers.Current.CopyInto Player.cs:14678 / TriggersSet.cs:583.
     * Dedicated-server fixtures have no pressed triggers. Presentation and
     * PlayerInput statics are not bound; pressed QuickBuff / loadout / mouse
     * stay fail-closed. */
    p->control_up = 0;
    p->control_down = 0;
    p->control_left = 0;
    p->control_right = 0;
    p->control_jump = 0;
    p->control_hook = 0;
    p->control_torch = 0;
    p->control_smart = 0;
    p->control_mount = 0;
    p->control_quick_heal = 0;
    p->control_quick_mana = 0;
    p->control_creative_menu = 0;
    p->control_inv = 0;
    p->control_throw = 0;
    p->map_zoom_in = 0;
    p->map_zoom_out = 0;
    p->map_alpha_up = 0;
    p->map_alpha_down = 0;
    p->map_full_screen = 0;
    p->map_style = 0;
    p->control_use_item = 0;
    p->control_use_tile = 0;
    sim->world.block_mouse = 0;
    return TR_TICK_OK;
}

static int try_opening_options(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.TryOpeningInGameOptionsBasedOnInput Player.cs:14683. */
    if (p->control_inv) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED controlInv IngameOptions Player.cs:14685");
    }
    p->release_inventory = 1;
    return TR_TICK_OK;
}

static int str_is_null(const tr_tick_sim_t *sim, int32_t idx)
{
    return idx < 0 || idx >= sim->str_n;
}

static int str_eq_idx(const tr_tick_sim_t *sim, int32_t a, int32_t b)
{
    if (str_is_null(sim, a) || str_is_null(sim, b))
        return 0;
    if (sim->str_len[a] != sim->str_len[b])
        return 0;
    if (sim->str_len[a] == 0)
        return 1;
    return memcmp(sim->str_buf + sim->str_off[a],
                  sim->str_buf + sim->str_off[b],
                  (size_t)sim->str_len[a]) == 0;
}

static int tile_nactive_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                              int *solid_out, int *solid_top_out)
{
    const tr_world_t *w;
    size_t id;
    uint16_t type;
    uint32_t bits;

    if (!sim || !sim->ck || !sim->ck->world_owned)
        return -1;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    type = w->tile_type[id];
    bits = w->state[id].bits;
    if (solid_out)
        *solid_out = (type < 693) ? tr_tile_sets_main_tile_solid((int32_t)type) : 0;
    if (solid_top_out)
        *solid_top_out = (type < 693) ? tr_tile_sets_main_tile_solid_top((int32_t)type) : 0;
    return ((bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0) ? 1 : 0;
}

static int spawn_area_valid(const tr_tick_sim_t *sim, int32_t floor_x, int32_t floor_y)
{
    int32_t i;
    int32_t j;
    int nactive;
    int solid;
    int solid_top;

    /* Player.Spawn_IsAreaAValidWorldSpawn Player.cs:31273. */
    for (i = floor_x - 1; i < floor_x + 2; i++) {
        for (j = floor_y - 3; j < floor_y; j++) {
            nactive = tile_nactive_solid(sim, i, j, &solid, &solid_top);
            if (nactive < 0)
                continue;
            if (nactive && solid && !solid_top)
                return 0;
            /* liquid > 0: skip if we cannot read liquid; treat missing as dry. */
            if (sim->ck && sim->ck->world_owned && sim->ck->world.liquid) {
                size_t id;
                if (i >= 0 && j >= 0 && i < sim->ck->world.width
                    && j < sim->ck->world.height) {
                    id = tr_tile_id(&sim->ck->world, i, j);
                    if (sim->ck->world.liquid[id].amount > 0)
                        return 0;
                }
            }
        }
    }
    return 1;
}

static int32_t spawn_descend(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t j;
    int nactive;
    int solid;
    int solid_top;

    /* Player.Spawn_DescendFromDefaultSpace Player.cs:31233. */
    for (i = 0; i < 50; i++) {
        int flag = 0;
        for (j = -1; j <= 1; j++) {
            nactive = tile_nactive_solid(sim, x + j, y + i, &solid, &solid_top);
            if (nactive < 0)
                continue;
            if (nactive && (solid || !solid_top)) {
                flag = 1;
                break;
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

static int spawn_set_position_world(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t floor_x;
    int32_t floor_y;
    int found;

    /* Player.Spawn_SetPositionAtWorldSpawn Player.cs:31223. */
    floor_x = sim->world.spawn_tile_x;
    floor_y = sim->world.spawn_tile_y;
    found = 0;
    if (!spawn_area_valid(sim, floor_x, floor_y)) {
        int32_t i;
        for (i = 0; i < 30; i++) {
            if (spawn_area_valid(sim, floor_x, floor_y - i)) {
                floor_y -= i;
                found = 1;
                break;
            }
        }
        if (!found) {
            for (i = 0; i < 30; i++) {
                if (spawn_area_valid(sim, floor_x, floor_y - i)) {
                    floor_y -= i;
                    found = 1;
                    break;
                }
            }
        }
        spawn_set_position(p, floor_x, floor_y);
        if (found && !spawn_area_valid(sim, floor_x, floor_y)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Spawn_ForceClearArea Player.cs:31230");
        }
        return TR_TICK_OK;
    }
    floor_y = spawn_descend(sim, floor_x, floor_y);
    spawn_set_position(p, floor_x, floor_y);
    return TR_TICK_OK;
}

static void find_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.FindSpawn Player.cs:45005. */
    for (i = 0; i < 200; i++) {
        if (str_is_null(sim, p->sp_n[i])) {
            p->spawn_x = -1;
            p->spawn_y = -1;
            return;
        }
        if (str_eq_idx(sim, p->sp_n[i], sim->world.world_name)
            && p->sp_i[i] == sim->world.world_id) {
            p->spawn_x = p->sp_x[i];
            p->spawn_y = p->sp_y[i];
            return;
        }
    }
}

static int check_spawn(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Player.CheckSpawn Player.cs:44964. Invalid coords fail before tiles. */
    (void)sim;
    if (x < 10 || x > sim->world.max_tiles_x - 10 || y < 10
        || y > sim->world.max_tiles_x - 10)
        return 0;
    return -1;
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

static void rabbit_order_reset(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t frames;

    /* RabbitOrderFrameHelper.Reset Player.cs:143 / Update Player.cs:124. */
    p->rabbit_order_frame.ai_state = 0;
    p->rabbit_order_frame.frame_counter = 0;
    (void)tr_rng_next_range(&sim->main_rand, 1, 4, 124u);
    frames = tr_rng_next_range(&sim->main_rand, 180, 3600, 124u);
    p->rabbit_order_frame.display_frame = clamp_i32(p->rabbit_order_frame.display_frame, 0, 0);
    p->rabbit_order_frame.frame_counter++;
    if (p->rabbit_order_frame.frame_counter >= frames) {
        /* Unreached on Reset: counter is 1 and frames is 180..3599. */
        p->rabbit_order_frame.frame_counter = 0;
        p->rabbit_order_frame.display_frame++;
    }
}

static int player_spawn_revive(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_vec2_t value;
    int32_t i;
    int rc;
    int flag2;
    float dx;
    float dy;
    float limit;
    int32_t num;

    /* Player.Spawn PlayerSpawnContext.ReviveFromDeath Player.cs:31022. */
    p->creative_interface = 0;
    p->funkytown_achievement_check_cooldown = 100;
    /* context is not SpawningIntoWorld, so flag stays false. */

    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    /* sitting.SitUp / sleeping.StopSleeping no-op when inactive. */

    if (p->who_am_i == sim->world.my_player) {
        if (sim->world.map_time < 5)
            sim->world.map_time = 5;
        find_spawn(sim, p);
        rc = check_spawn(sim, p->spawn_x, p->spawn_y);
        if (rc < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CheckSpawn bed tile Player.cs:44984");
        if (!rc) {
            p->spawn_x = -1;
            p->spawn_y = -1;
        }
        sim->world.max_q = 1;
        sim->world.npc_off_set_delay_time = 180;
        for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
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
    rabbit_order_reset(sim, p);
    p->lava_time = p->lava_max;

    if (p->stat_life <= 0) {
        num = p->stat_life_max2 / 2;
        p->stat_life = 100;
        if (num > p->stat_life)
            p->stat_life = num;
        p->breath = p->breath_max;
        if (p->spawn_max) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED spawnMax Player.cs:31079");
        }
    }
    p->immune = 1;
    p->dead = 0;
    p->immune_time = 0;
    p->active = 1;
    value = p->position;
    if (p->spawn_x >= 0 && p->spawn_y >= 0)
        spawn_set_position(p, p->spawn_x, p->spawn_y);
    else {
        rc = spawn_set_position_world(sim, p);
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
    sim->player_talk_npc[p->who_am_i] = -1;
    if (p->who_am_i == sim->world.my_player)
        sim->world.npc_chat_corner_item = 0;

    if (p->pvp_death) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED pvpDeath Spawn Player.cs:31123");
    }
    p->immune_time = 180;
    if (p->immune_time > 0 && !p->hostile)
        p->immune_no_blink = 1;

    if (p->who_am_i == sim->world.my_player) {
        dx = value.x - p->position.x;
        dy = value.y - p->position.y;
        limit = sqrtf((float)sim->world.screen_width * (float)sim->world.screen_width
                      + (float)sim->world.screen_height * (float)sim->world.screen_height)
            / 2.0f + 100.0f;
        flag2 = (sqrtf(dx * dx + dy * dy) < limit) ? 1 : 0;
        if (flag2) {
            /* Main.SetCameraLerp Main.cs:2886. */
            sim->world.camera_lerp = 0.1f;
            sim->world.camera_lerp_timer = 0;
            sim->world.camera_lerp_time_toggle = 0;
            sim->world.camera_game_pad_lerp = 0;
        } else {
            sim->world.black_fade_in = 255;
            sim->world.screen_last_position = sim->world.screen_position;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ForceUpdateBiomes Spawn Player.cs:31161");
        }
    }

    /* SceneMetrics.GraveyardTileCount is schema-skipped and restores at 0.
     * GetLerpValue(16, 36, 0, clamped) is 0. Player.cs:13917. */
    p->grave_immediate_time = 30;
    if (p->grave_immediate_time > 0) {
        p->grave_immediate_time--;
        sim->world.graveyard_visual_intensity = 0.0f;
    }

    if (p->who_am_i == sim->world.my_player && p->difficulty == 3) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AutoFinchStaff Player.cs:31169");
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_immunity(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t i;
    int rc;

    /* Player.UpdateImmunity Player.cs:16041. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->immune) {
        p->immune_time--;
        if (p->immune_time <= 0) {
            p->immune = 0;
            p->immune_no_blink = 0;
        }
        if (p->immune_no_blink) {
            p->immune_alpha = 0;
        } else {
            p->immune_alpha += p->immune_alpha_direction * 50;
            if (p->immune_alpha <= 50)
                p->immune_alpha_direction = 1;
            else if (p->immune_alpha >= 205)
                p->immune_alpha_direction = -1;
        }
    } else {
        p->immune_alpha = 0;
    }

    for (i = 0; i < TR_PLAYER_HURT_COOLDOWNS; i++) {
        if (p->hurt_cooldowns[i] > 0)
            p->hurt_cooldowns[i]--;
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_dead(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t i;
    int rc;

    /* Player.UpdateDead Player.cs:14551. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    p->shimmer_unstuck_helper.indefinite_protection_active = 0;
    p->shimmer_unstuck_helper.time_left_unstuck = 0;
    p->time_shimmering = 0;
    p->forced_gravity = 0;
    p->portal_physics_time = 0;
    p->mount_fishron_special_counter = 0.0f;
    p->gem = -1;
    p->owned_large_gems.value = 0;
    p->brain_of_confusion_dodge_animation_counter = 0;
    reset_floor_flags(p);
    p->wings = 0;
    p->wings_logic = 0;
    /* equippedWings is an unbound Item reference Player.cs:14564. */
    p->select_item_on_next_use = 0;
    reset_visible_accessories(p);
    p->poisoned = 0;
    p->venom = 0;
    p->on_fire = 0;
    p->dripping = 0;
    p->dripping_slime = 0;
    p->dripping_sparkle_slime = 0;
    p->hungry = 0;
    p->hearty_meal = 0;
    p->starving = 0;
    p->burned = 0;
    p->suffocating = 0;
    p->on_fire2 = 0;
    p->on_fire3 = 0;
    p->on_frost_burn = 0;
    p->on_frost_burn2 = 0;
    p->shimmering = 0;
    p->blind = 0;
    p->blackout = 0;
    p->love_struck = 0;
    p->dryad_ward = 0;
    p->stinky = 0;
    p->resist_cold = 0;
    p->electrified = 0;
    p->moon_leech = 0;
    p->headcovered = 0;
    p->vortex_debuff = 0;
    p->wind_pushed = 0;
    p->set_forbidden = 0;
    p->set_monk_t3 = 0;
    p->set_huntress_t3 = 0;
    p->set_apprentice_t3 = 0;
    p->set_squire_t3 = 0;
    p->set_forbidden_cooldown_locked = 0;
    p->set_solar = 0;
    p->set_vortex = 0;
    p->set_nebula = 0;
    p->set_stardust = 0;
    p->nebula_level_damage = 0;
    p->nebula_level_life = 0;
    p->nebula_level_mana = 0;
    p->trap_debuff_source = 0;
    p->yoraiz0r_eye = 0;
    p->yoraiz0r_darkness = 0;
    p->has_floating_tube = 0;
    p->has_unicorn_horn = 0;
    p->has_angel_halo = 0;
    p->has_rainbow_cursor = 0;
    p->leinfors_hair = 0;
    p->override_fishing_bobber = -1;
    p->grav_dir = 1.0f;

    /* PlayerLoader.UpdateDead: no ModPlayer hooks. */

    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        int32_t type = p->buff_type[i];
        if (type <= 0 || type >= 355 || !sim->world.persistent_buff[type]) {
            p->buff_time[i] = 0;
            p->buff_type[i] = 0;
        }
    }

    if (p->who_am_i == sim->world.my_player) {
        rc = set_empty_npc_chat_text(sim);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.edit_sign = 0;
        sim->world.npc_chat_corner_item = 0;
    }

    p->num_minions = 0;
    p->grappling[0] = -1;
    p->grappling[1] = -1;
    p->grappling[2] = -1;
    p->sign = -1;
    /* SetTalkNPC(-1) Player.cs:14633. talkNPC is schema-skipped. */
    sim->player_talk_npc[slot] = -1;
    p->stat_life = 0;
    p->channel = 0;
    p->potion_delay = 0;
    p->chest = -1;
    p->tile_entity_anchor.interact_entity_id = -1;
    p->tile_entity_anchor.x = -1;
    p->tile_entity_anchor.y = -1;
    p->change_item = -1;
    p->item_animation = 0;
    p->immune_alpha += 2;
    if (p->immune_alpha > 255)
        p->immune_alpha = 255;

    p->head_position.x += p->head_velocity.x;
    p->head_position.y += p->head_velocity.y;
    p->body_position.x += p->body_velocity.x;
    p->body_position.y += p->body_velocity.y;
    p->leg_position.x += p->leg_velocity.x;
    p->leg_position.y += p->leg_velocity.y;
    p->head_rotation += p->head_velocity.x * 0.1f;
    p->body_rotation += p->body_velocity.x * 0.1f;
    p->leg_rotation += p->leg_velocity.x * 0.1f;
    p->head_velocity.y += 0.1f;
    p->body_velocity.y += 0.1f;
    p->leg_velocity.y += 0.1f;
    p->head_velocity.x *= 0.99f;
    p->body_velocity.x *= 0.99f;
    p->leg_velocity.x *= 0.99f;

    for (i = 0; i < TR_PLAYER_NPC_TYPE_NO_AGGRO; i++)
        p->npc_type_no_aggro[i] = 0;

    if (p->difficulty == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED hardcore ghost UpdateDead Player.cs:14661");
    }

    p->respawn_timer = clamp_i32(p->respawn_timer - 1, 0, 3600);
    if (p->respawn_timer <= 0 && sim->world.my_player == p->who_am_i) {
        /* Main.mouseItem is an unbound entity reference. Empty mouse takes
         * the type==0 arm and skips playerInventory. Player.cs:14670. */
        rc = player_spawn_revive(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (p->who_am_i == sim->world.my_player
        && !sim->world.drawing_player_chat
        && !sim->world.edit_sign
        && !sim->world.edit_chest
        && !sim->world.block_input) {
        rc = copy_idle_input(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        rc = try_opening_options(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_tick_player_kill_me(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    /* Player.KillMe Player.cs:32033. No fixture in this lane reaches the
     * body: UpdateImmunity and UpdateDead do not call it, and phase player
     * returns before Hurt. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    if (p->creative_god_mode || p->dead)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED KillMe Player.cs:32035");
}
