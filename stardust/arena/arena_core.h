/* arena_core.h: the arena tick, locomotion, actions and observation.
 *
 * tg_tick mirrors one tick_env tick: tr_tick_apply_action,
 * tr_tick_run_in_world (Main.DoUpdateInWorld, phase order of
 * src/tick/tick_in_world.c), rl_locomotion, and the arena critter despawn.
 * Phase bodies live in arena_phase_world.h (player, spawn, time, world,
 * invasion), arena_npc.h (NPC slots) and arena_combat.h (item check,
 * projectiles, items, grab). Observation and info layouts are tick_env's,
 * so a policy trained here runs unchanged on tick_env.
 */
#ifndef TG_ARENA_CORE_H
#define TG_ARENA_CORE_H

#include "arena_dev.h"

#include "arena_phase_world.h"
#include "arena_npc.h"
#include "arena_combat.h"
#include "arena_player_full.h"

enum {
    TG_ACT = 6,
    TG_GRID_W = 21,
    TG_GRID_H = 15,
    TG_NPCS = 6,
    TG_ITEMS = 4,
    TG_OBS = 11 + TG_GRID_W * TG_GRID_H + TG_NPCS * 5 + TG_ITEMS * 3 + 3 + 5 + 3,
    TG_INFO = 24
};

typedef struct {
    uint8_t left, right, jump, use;
    int32_t mouse_x, mouse_y;
    int32_t selected_item;
} tg_action_t;

TG_HD static inline int tg_is_monster(const tg_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0 && n->life_max > 1;
}

TG_HD static inline float tg_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* tick_env make_action. */
TG_HD static TG_FN void tg_make_action(const tg_sim_t *sim, const int32_t *a, tg_action_t *act)
{
    const float dirs[8][2] = {
        {1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
        {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}
    };
    const tg_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t aim = a[3];
    float tx = 0.0f;
    float ty = 0.0f;
    memset(act, 0, sizeof(*act));
    if (aim == 8) {
        float best = 1e18f;
        int32_t i;
        tx = (float)p->direction * 48.0f;
        for (i = 0; i < sim->npc_count; i++) {
            const tg_npc_t *n = &sim->npcs[i];
            float dx;
            float dy;
            if (!tg_is_monster(n))
                continue;
            dx = n->position.x + (float)n->width * 0.5f - cx;
            dy = n->position.y + (float)n->height * 0.5f - cy;
            if (dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                tx = dx;
                ty = dy;
            }
        }
    } else {
        aim &= 7;
        tx = dirs[aim][0] * 48.0f;
        ty = dirs[aim][1] * 48.0f;
    }
    act->left = a[0] == 1;
    act->right = a[0] == 2;
    act->jump = a[1] ? 1u : 0u;
    act->use = a[2] ? 1u : 0u;
    act->mouse_x = (int32_t)(cx + tx);
    act->mouse_y = (int32_t)(cy + ty);
    act->selected_item = a[4] >= 0 && a[4] < 5 ? a[4] : 0;
}

/* tr_tick_apply_action (LuminiteTickTape.ApplyAction, tick_in_world.c 24):
 * the arena's actions never press up, down, interact, grapple or the mouse
 * buttons. */
TG_HD static TG_FN void tg_apply_action(tg_sim_t *sim, const tg_action_t *a)
{
    tg_player_t *p = &sim->players[0];
    p->control_left = a->left;
    p->control_right = a->right;
    p->control_up = 0;
    p->control_down = 0;
    p->control_jump = a->jump;
    p->control_use_item = a->use;
    p->control_use_tile = 0;
    p->control_hook = 0;
    p->control_throw = 0;
    p->control_mount = 0;
    p->control_quick_heal = 0;
    p->control_quick_mana = 0;
    p->selected_item = a->selected_item;
    p->is_controlled_by_film = 1;
    sim->world.mouse_x = a->mouse_x;
    sim->world.mouse_y = a->mouse_y;
}

/* tick_in_world.c: with player_update_full, the composed Player.Update
 * tail runs right after the player phase (ItemCheck and GrabItems inside
 * it), then Main.gameUpdateCount++ (the abort-mode block is skipped). */
TG_HD static TG_FN int tg_phase_full_tail(tg_sim_t *sim)
{
    int rc;
    if (sim->players[0].active) {
        rc = tr_player_update_full_tail(sim, sim->world.my_player);
        if (rc)
            return rc;
    }
    sim->world.game_update_count++;
    return TG_OK;
}

/* tick_in_world.c sim->arena_despawn_critters (tick_env --arena 1): right
 * after NPC.SpawnNPC every NPC with a catchItem is deactivated. */
TG_HD static TG_FN void tg_despawn_critters(tg_sim_t *sim)
{
    int32_t q;
    if (!sim->despawn_critters)
        return;
    for (q = 0; q < sim->npc_count; q++)
        if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
            sim->npcs[q].active = 0;
}

/* tr_tick_run_in_world, src/tick/tick_in_world.c. Steps that only write
 * fields the arena does not keep are omitted. */
TG_HD static TG_FN int tg_run_in_world(tg_sim_t *sim)
{
    int32_t i;
    int rc;
    rc = tg_phase_player(sim);
    if (rc)
        return rc;
    if (sim->player_update_full)
        rc = tg_phase_full_tail(sim);
    else
        rc = tg_phase_after_player(sim);
    if (rc)
        return rc;
    rc = tg_phase_spawn(sim);
    if (rc)
        return rc;
    tg_despawn_critters(sim);
    rc = tg_phase_before_npcs(sim);
    if (rc)
        return rc;
    for (i = 0; i < sim->npc_count; i++) {
        rc = tg_phase_npc(sim, i);
        if (rc)
            return rc;
    }
    rc = tg_phase_gore(sim);
    if (rc)
        return rc;
    for (i = 0; i < sim->projectile_count; i++) {
        rc = tg_phase_projectile(sim, i);
        if (rc)
            return rc;
    }
    rc = tg_phase_before_items(sim);
    if (rc)
        return rc;
    for (i = 0; i < sim->item_count; i++) {
        rc = tg_phase_item(sim, i);
        if (rc)
            return rc;
    }
    rc = tg_dust_update(sim); /* tr_tick_phase_dust */
    if (rc)
        return rc;
    rc = tg_phase_time(sim);
    if (rc)
        return rc;
    rc = tg_phase_world(sim);
    if (rc)
        return rc;
    rc = tg_phase_invasion(sim);
    if (rc)
        return rc;
    /* tick_in_world.c: the cameraLerp ramp after SetCameraLerp (Main.cs:14398). */
    if (sim->world.camera_lerp > 0.0f) {
        sim->world.camera_lerp_timer++;
        if (sim->world.camera_lerp_timer >= sim->world.camera_lerp_time_toggle)
            sim->world.camera_lerp += (float)((sim->world.camera_lerp_timer
                                               - sim->world.camera_lerp_time_toggle) / 3 + 1)
                * 0.001f;
        if (sim->world.camera_lerp > 1.0f)
            sim->world.camera_lerp = 1.0f;
    }
    if (!sim->player_update_full) {
        tg_player_t *p = &sim->players[0];
        if (p->active) {
            if (p->control_use_item || p->item_animation > 0 || sim->world.mouse_x != 0
                || sim->world.mouse_y != 0) {
                rc = tg_item_check(sim, 0);
                if (rc)
                    return rc;
            }
            rc = tg_grab_items(sim, 0);
            if (rc)
                return rc;
        }
    }
    return TG_OK;
}

/* tick_env rl_step_up / rl_locomotion (RL locomotion, not oracle-verified;
 * see the comment there). */
TG_HD static TG_FN void tg_step_up(const tg_sim_t *sim, tg_player_t *p)
{
    const tr_world_t *w = &sim->tiles.world;
    int32_t dir = p->velocity.x < 0.0f ? -1 : (p->velocity.x > 0.0f ? 1 : 0);
    float nx;
    int32_t tx;
    int32_t ty;
    int k;
    if (dir == 0 || p->velocity.y < 0.0f)
        return;
    nx = p->position.x + p->velocity.x;
    tx = (int32_t)((nx + (float)(p->width / 2) + (float)((p->width / 2 + 1) * dir)) / 16.0f);
    ty = (int32_t)((p->position.y + (float)p->height - 1.0f) / 16.0f);
    if (tx < 1 || ty < 4 || tx >= w->width - 1 || ty >= w->height - 1)
        return;
    {
        size_t id = tr_tile_id(w, tx, ty);
        uint16_t t = tg_rd_tile_type(w, id);
        if (!(tg_rd_state(w, id).bits & TR_STATE_ACTIVE) || t >= 699
            || !sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
            return;
    }
    for (k = 1; k <= 3; k++) {
        size_t id = tr_tile_id(w, tx, ty - k);
        uint16_t t = tg_rd_tile_type(w, id);
        if ((tg_rd_state(w, id).bits & TR_STATE_ACTIVE) && t < 699 && sim->world.tile_solid[t]
            && !sim->world.tile_solid_top[t])
            return;
    }
    {
        float top = (float)(ty * 16);
        float rise = p->position.y + (float)p->height - top;
        if (rise > 0.0f && rise <= 16.1f) {
            p->position.y = top - (float)p->height;
            p->step_speed = rise < 9.0f ? 1.0f : 2.0f;
        }
    }
}

TG_HD static TG_FN void tg_locomotion(tg_sim_t *sim)
{
    tg_player_t *p = &sim->players[0];
    tr_collision_ctx_t ctx;
    float acc = p->run_acceleration > 0.0f ? p->run_acceleration : 0.08f;
    float maxrun = p->max_run_speed > 0.0f ? p->max_run_speed : 3.0f;
    float slow = p->run_slowdown > 0.0f ? p->run_slowdown : 0.2f;
    float jspeed = sim->world.player_jump_speed > 0.0f ? sim->world.player_jump_speed : 5.01f;
    float grav = sim->world.player_default_gravity > 0.0f ? sim->world.player_default_gravity : 0.4f;
    float maxfall = 10.0f;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec4_t sl;

    if (!p->active || p->dead)
        return;
    if (p->control_left && p->velocity.x > -maxrun) {
        if (p->velocity.x > slow)
            p->velocity.x -= slow;
        p->velocity.x -= acc;
        if (p->item_animation == 0)
            p->direction = -1;
    } else if (p->control_right && p->velocity.x < maxrun) {
        if (p->velocity.x < -slow)
            p->velocity.x += slow;
        p->velocity.x += acc;
        if (p->item_animation == 0)
            p->direction = 1;
    } else if (p->velocity.y == 0.0f) {
        if (p->velocity.x > slow)
            p->velocity.x -= slow;
        else if (p->velocity.x < -slow)
            p->velocity.x += slow;
        else
            p->velocity.x = 0.0f;
    } else {
        if (p->velocity.x > slow * 0.5f)
            p->velocity.x -= slow * 0.5f;
        else if (p->velocity.x < -slow * 0.5f)
            p->velocity.x += slow * 0.5f;
        else
            p->velocity.x = 0.0f;
    }
    if (p->control_jump) {
        if (p->jump > 0) {
            if (p->velocity.y == 0.0f) {
                p->jump = 0;
            } else {
                p->velocity.y = -jspeed;
                p->jump--;
            }
        } else if (p->velocity.y == 0.0f && p->release_jump) {
            p->velocity.y = -jspeed;
            p->jump = 15;
        }
        p->release_jump = 0;
    } else {
        p->jump = 0;
        p->release_jump = 1;
    }
    p->velocity.y += grav;
    if (p->velocity.y > maxfall)
        p->velocity.y = maxfall;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = (tr_world_t *)&sim->tiles.world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    if (p->velocity.y >= grav && !p->control_down)
        tg_step_up(sim, p);
    pos.x = p->position.x;
    pos.y = p->position.y;
    vel.x = p->velocity.x;
    vel.y = p->velocity.y;
    vel = tr_collision_tile_collision(&ctx, pos, vel, p->width, p->height,
                                      p->control_down ? 1 : 0, 0, 1);
    if (ctx.up)
        p->jump = 0;
    sl = tr_collision_slope_collision(&ctx, pos, vel, p->width, p->height, grav, 0);
    p->position.x = sl.x;
    p->position.y = sl.y;
    p->velocity.x = sl.z;
    p->velocity.y = sl.w;
    p->position.x += p->velocity.x;
    p->position.y += p->velocity.y;
    if (p->position.x < 41.0f * 16.0f)
        p->position.x = 41.0f * 16.0f;
    if (p->position.x > (float)(sim->world.max_tiles_x - 42) * 16.0f)
        p->position.x = (float)(sim->world.max_tiles_x - 42) * 16.0f;
    /* tick_env --fence (sim->fence_tiles): same clamp around the spawn. */
    if (sim->fence_tiles > 0) {
        int32_t fcx = sim->fence_x > 0 ? sim->fence_x : sim->world.spawn_tile_x;
        float lo = (float)(fcx - sim->fence_tiles) * 16.0f;
        float hi = (float)(fcx + sim->fence_tiles) * 16.0f;
        if (p->position.x < lo)
            p->position.x = lo;
        if (p->position.x > hi)
            p->position.x = hi;
    }
}

/* tick_env te_fence: the --fence clamp after the full Player.Update. */
TG_HD static TG_FN void tg_fence(tg_sim_t *sim)
{
    tg_player_t *p = &sim->players[0];
    if (sim->fence_tiles > 0) {
        int32_t fcx = sim->fence_x > 0 ? sim->fence_x : sim->world.spawn_tile_x;
        float lo = (float)(fcx - sim->fence_tiles) * 16.0f;
        float hi = (float)(fcx + sim->fence_tiles) * 16.0f;
        if (p->position.x < lo)
            p->position.x = lo;
        if (p->position.x > hi)
            p->position.x = hi;
    }
}

/* One tick_env tick (one of frame_skip). Returns the tick rc; sim->err
 * holds the unported site when rc != 0. */
TG_HD static TG_FN int tg_tick(tg_sim_t *sim, const int32_t *a)
{
    tg_action_t act;
    int rc;
    int32_t q;
    tg_make_action(sim, a, &act);
    /* tick_env te_tick: the 0083 client frame (a no-op on a dedicated
     * server), the tape line, the screen-relative mouse, the world update. */
    rc = tr_client_frame_before_tick(sim, 0);
    if (rc)
        return rc;
    tg_apply_action(sim, &act);
    tr_client_frame_after_action(sim, act.use, 0);
    sim->in_world_tick = 1;
    rc = tg_run_in_world(sim);
    sim->in_world_tick = 0;
    if (rc == TG_DIED)
        return TG_OK; /* the death tick ends the episode (tg_fail) */
    if (rc)
        return rc;
    if (sim->err)
        return sim->err; /* a lifted void path recorded an unported site */
    if (!tg_sparse_ok(sim))
        return tg_fail(sim, TG_ERR_UNPORTED, 990001u); /* sparse array index outside the stored set */
    if (sim->tiles.overflow)
        return tg_fail(sim, TG_ERR_UNPORTED, 990002u); /* tile overlay full (TG_TILE_OV_CAP) */
    if (!sim->player_update_full)
        tg_locomotion(sim);
    else
        tg_fence(sim);
    if (sim->god)
        sim->players[0].stat_life = sim->players[0].stat_life_max2; /* tick_env --god (parity only) */
    for (q = 0; q < sim->npc_count; q++)
        if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
            sim->npcs[q].active = 0;
    sim->players[0].is_controlled_by_film = 0;
    sim->world.ded_serv = sim->client.on ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    return TG_OK;
}

/* tick_env te_track / track_step. */
typedef struct {
    int32_t npc_life[TG_NPC_CAP];
    int32_t npc_type[TG_NPC_CAP];
    uint8_t npc_live[TG_NPC_CAP];
    int32_t life;
    int32_t spawns; /* monsters that became active this episode */
} tg_track_t;

TG_HD static TG_FN void tg_track_init(const tg_sim_t *sim, tg_track_t *t)
{
    int32_t i;
    memset(t, 0, sizeof(*t));
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *n = &sim->npcs[i];
        t->npc_live[i] = n->active ? 1u : 0u;
        t->npc_life[i] = n->life;
        t->npc_type[i] = n->type;
    }
    t->life = sim->players[0].stat_life;
}

TG_HD static TG_FN void tg_track_step(const tg_sim_t *sim, tg_track_t *t, float *dealt, float *kills,
                                float *hits, float *taken)
{
    int32_t i;
    const tg_player_t *p = &sim->players[0];
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *n = &sim->npcs[i];
        if ((!t->npc_live[i] || n->type != t->npc_type[i]) && tg_is_monster(n))
            t->spawns++;
        if (t->npc_live[i] && !n->town_npc && !n->friendly && n->catch_item == 0) {
            if (n->active && n->type == t->npc_type[i] && n->life < t->npc_life[i]) {
                *dealt += (float)(t->npc_life[i] - n->life);
                *hits += 1.0f;
            } else if (!n->active && t->npc_life[i] > 0 && n->life <= 0) {
                /* A kill: alive last tick, inactive now with life <= 0. A
                 * despawn (NPC.CheckActive) leaves life > 0 in netMode 0. A
                 * one-hit kill from full life counts too (it did not before:
                 * arena-dawn-pol-50000 tick 7,365, a 14/14 green slime). */
                *dealt += (float)t->npc_life[i];
                *kills += 1.0f;
                *hits += 1.0f;
            }
        }
        t->npc_live[i] = n->active ? 1u : 0u;
        t->npc_life[i] = n->life;
        t->npc_type[i] = n->type;
    }
    if (p->stat_life < t->life)
        *taken += (float)(t->life - p->stat_life);
    t->life = p->stat_life;
}

TG_HD static TG_FN void tg_inv_counts(const tg_player_t *p, float *coins, float *gel, float *dirt,
                                float *stone, float *wood, float *total)
{
    int k;
    *coins = *gel = *dirt = *stone = *wood = *total = 0.0f;
    for (k = 0; k < 59; k++) {
        const tg_item_t *it = &p->inventory[k];
        float s;
        if (it->type <= 0 || it->stack <= 0)
            continue;
        s = (float)it->stack;
        *total += s;
        switch (it->type) {
        case 71: *coins += s; break;
        case 72: *coins += s * 100.0f; break;
        case 73: *coins += s * 10000.0f; break;
        case 74: *coins += s * 1000000.0f; break;
        case 23: *gel += s; break;
        case 2: *dirt += s; break;
        case 3: *stone += s; break;
        case 9: *wood += s; break;
        default: break;
        }
    }
}

/* tick_env observe, split so the GPU env can build the tile grid with a
 * whole warp: tg_obs_head writes obs[0..10], tg_obs_cell one grid value,
 * tg_obs_tail obs[11+315..] and info. tg_observe runs all three. */
TG_HD static inline void tg_obs_center(const tg_sim_t *sim, float *cx, float *cy)
{
    const tg_player_t *p = &sim->players[0];
    *cx = p->position.x + (float)p->width * 0.5f;
    *cy = p->position.y + (float)p->height * 0.5f;
}

TG_HD static TG_FN void tg_obs_head(const tg_sim_t *sim, float *obs)
{
    const tg_player_t *p = &sim->players[0];
    float cx, cy;
    int32_t i;
    int o = 0;
    tg_obs_center(sim, &cx, &cy);
    obs[o++] = tg_clampf(p->velocity.x / 8.0f, -2.0f, 2.0f);
    obs[o++] = tg_clampf(p->velocity.y / 8.0f, -2.0f, 2.0f);
    obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    obs[o++] = (float)p->direction;
    obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
    obs[o++] = p->item_animation > 0 ? 1.0f : 0.0f;
    obs[o++] = p->release_use_item ? 1.0f : 0.0f;
    obs[o++] = tg_clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
    {
        int reach_slot = o;
        obs[o++] = 0.0f;
        obs[o++] = 1.0f;
        obs[o++] = p->selected_item == 0 ? 1.0f : 0.0f;
        for (i = 0; i < sim->npc_count; i++) {
            const tg_npc_t *n = &sim->npcs[i];
            float dx;
            float dy;
            float d;
            if (!tg_is_monster(n))
                continue;
            dx = n->position.x + (float)n->width * 0.5f - cx;
            dy = n->position.y + (float)n->height * 0.5f - cy;
            d = sqrtf(dx * dx + dy * dy) / 16.0f;
            if (d < 2.5f)
                obs[reach_slot] = 1.0f;
            if (d / 50.0f < obs[reach_slot + 1])
                obs[reach_slot + 1] = d / 50.0f;
        }
    }
}

/* Grid cell k (row-major, TG_GRID_W wide) around the player's tile. */
TG_HD static TG_FN float tg_obs_cell(const tg_sim_t *sim, int k)
{
    const tr_world_t *w = &sim->tiles.world;
    float cx, cy;
    int32_t tx;
    int32_t ty;
    int32_t x;
    int32_t y;
    tg_obs_center(sim, &cx, &cy);
    tx = (int32_t)(cx / 16.0f);
    ty = (int32_t)(cy / 16.0f);
    x = tx - TG_GRID_W / 2 + k % TG_GRID_W;
    y = ty - TG_GRID_H / 2 + k / TG_GRID_W;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 1.0f;
    {
        size_t id = tr_tile_id(w, x, y);
        if (tg_rd_state(w, id).bits & TR_STATE_ACTIVE) {
            uint16_t t = tg_rd_tile_type(w, id);
            if (t < 699 && sim->world.tile_solid[t])
                return sim->world.tile_solid_top[t] ? 0.5f : 1.0f;
            return 0.1f;
        }
        if (w->liquid && tg_rd_liquid(w, id).amount > 0)
            return -0.5f;
    }
    return 0.0f;
}

/* Nearest monster distance in tiles (-1 if none) and gel count: the two
 * info values the reward reads, without building the observation. */
TG_HD static TG_FN void tg_reward_inputs(const tg_sim_t *sim, float *nearest_tiles, float *gel_out)
{
    float cx, cy;
    float nearest_hostile = 1e9f;
    float coins, gel, dirt, stone, wood, total;
    int32_t i;
    tg_obs_center(sim, &cx, &cy);
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        float d;
        if (!n->active || !tg_is_monster(n))
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        if (d < nearest_hostile)
            nearest_hostile = d;
    }
    tg_inv_counts(&sim->players[0], &coins, &gel, &dirt, &stone, &wood, &total);
    *nearest_tiles = nearest_hostile < 1e8f ? nearest_hostile / 16.0f : -1.0f;
    *gel_out = gel;
}

/* obs[TG_OBS - tail .. TG_OBS) = NPCs, items, time, inventory; plus info. */
enum { TG_OBS_TAIL = TG_NPCS * 5 + TG_ITEMS * 3 + 3 + 5 + 3 };

TG_HD static TG_FN void tg_obs_tail(const tg_sim_t *sim, float *obs, float *info, int dead, int err,
                              int32_t ticks)
{
    const tg_player_t *p = &sim->players[0];
    float cx, cy;
    float coins, gel, dirt, stone, wood, total;
    int32_t i;
    int o = 0;
    int k;
    float best_d[TG_NPCS];
    int32_t best_i[TG_NPCS];
    float nearest_hostile = 1e9f;
    float nh_dx = 0.0f;
    float nh_dy = 0.0f;
    int32_t hostile = 0;
    tg_obs_center(sim, &cx, &cy);
    for (k = 0; k < TG_NPCS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *n = &sim->npcs[i];
        float dx;
        float dy;
        float d;
        if (!n->active)
            continue;
        dx = n->position.x + (float)n->width * 0.5f - cx;
        dy = n->position.y + (float)n->height * 0.5f - cy;
        d = sqrtf(dx * dx + dy * dy);
        if (tg_is_monster(n)) {
            hostile++;
            if (d < nearest_hostile) {
                nearest_hostile = d;
                nh_dx = dx;
                nh_dy = dy;
            }
        }
        for (k = 0; k < TG_NPCS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TG_NPCS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TG_NPCS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tg_npc_t *n = &sim->npcs[best_i[k]];
            obs[o++] = (n->position.x + (float)n->width * 0.5f - cx) / 800.0f;
            obs[o++] = (n->position.y + (float)n->height * 0.5f - cy) / 800.0f;
            obs[o++] = n->life_max > 0 ? (float)n->life / (float)n->life_max : 0.0f;
            obs[o++] = tg_is_monster(n) ? 1.0f : 0.0f;
            obs[o++] = 1.0f;
        } else {
            for (i = 0; i < 5; i++)
                obs[o++] = 0.0f;
        }
    }
    for (k = 0; k < TG_ITEMS; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (i = 0; i < sim->item_count; i++) {
        const tg_item_t *it = &sim->items[i];
        float dx;
        float dy;
        float d;
        if (!it->active)
            continue;
        dx = it->position.x - cx;
        dy = it->position.y - cy;
        d = sqrtf(dx * dx + dy * dy);
        for (k = 0; k < TG_ITEMS; k++) {
            if (d < best_d[k]) {
                int m;
                for (m = TG_ITEMS - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (k = 0; k < TG_ITEMS; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tg_item_t *it = &sim->items[best_i[k]];
            obs[o++] = (it->position.x - cx) / 800.0f;
            obs[o++] = (it->position.y - cy) / 800.0f;
            obs[o++] = 1.0f;
        } else {
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
            obs[o++] = 0.0f;
        }
    }
    obs[o++] = sim->world.day_time ? 1.0f : 0.0f;
    obs[o++] = (float)sin(sim->world.time / 54000.0 * 3.14159265);
    obs[o++] = (float)cos(sim->world.time / 54000.0 * 3.14159265);
    tg_inv_counts(p, &coins, &gel, &dirt, &stone, &wood, &total);
    /* Inventory counts squashed by x / (x + k): division rounds the same
     * on the CPU and the GPU, log1pf does not (glibc and CUDA differ by an
     * ulp on some values, which broke GPU-to-host observation parity once
     * coins drop). */
    obs[o++] = gel / (gel + 20.0f);
    obs[o++] = dirt / (dirt + 50.0f);
    obs[o++] = stone / (stone + 50.0f);
    obs[o++] = wood / (wood + 50.0f);
    obs[o++] = coins / (coins + 1000.0f);
    /* Nearest monster at any distance: the NPC slots above stop at 800 px
     * and slimes spawn off screen, farther than that. */
    obs[o++] = nearest_hostile < 1e8f ? tg_clampf(nh_dx / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? tg_clampf(nh_dy / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? 1.0f : 0.0f;

    if (info) {
        info[0] = cx / 16.0f;
        info[1] = cy / 16.0f;
        info[2] = p->velocity.x;
        info[3] = p->velocity.y;
        info[4] = (float)p->stat_life;
        info[5] = (float)p->stat_life_max2;
        info[6] = dead ? 1.0f : 0.0f;
        info[10] = coins;
        info[11] = gel;
        info[12] = dirt;
        info[13] = stone;
        info[14] = wood;
        info[15] = total;
        info[16] = (float)hostile;
        info[17] = nearest_hostile < 1e8f ? nearest_hostile / 16.0f : -1.0f;
        info[18] = err ? 1.0f : 0.0f;
        info[19] = (float)ticks;
        info[20] = (float)sim->world.time;
        info[22] = sim->world.day_time ? 1.0f : 0.0f;
        info[23] = (float)p->selected_item;
    }
}

/* tick_env observe: TG_OBS floats, TG_INFO info floats (7..9 and 21 are
 * the caller's per-step dealt, kills, taken, hits). */
TG_HD static TG_FN void tg_observe(const tg_sim_t *sim, float *obs, float *info, int dead, int err,
                             int32_t ticks)
{
    int k;
    tg_obs_head(sim, obs);
    for (k = 0; k < TG_GRID_W * TG_GRID_H; k++)
        obs[11 + k] = tg_obs_cell(sim, k);
    tg_obs_tail(sim, obs + 11 + TG_GRID_W * TG_GRID_H, info, dead, err, ticks);
}

#include "arena_light.h"
#include "arena_obs_px.h"

#endif
