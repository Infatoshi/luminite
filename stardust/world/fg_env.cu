/* fg_env.cu: the full GPU tick as a training env (API in fg_env.h).
 *
 * full_gpu.cu's machinery (blob, upload, shared pieces, device reset) with
 * a step kernel in place of k_run's scripted loop. Observation, actions
 * and the kill tracker are hellstone/tests/tick_env.c's, ported line for
 * line onto the device sim (tile reads go through the world's changed-tile
 * table, tg_tiles.h). With FG_ENV_MAIN this file is also fg_bench, a
 * stand-alone timing and smoke run:
 *
 *   fg_bench BLOB [worlds] [steps] [random 0/1]
 *
 * FG_ARCH_SLOTS, FG_ARCH_P and FG_CELL_TILES turn on the state archive.
 * random 1 draws uniform actions inside the step kernel (the env's
 * random_actions option), 0 feeds the action buffer from a hash. FG_SCRIPTED=1
 * drives the step kernel with fp_action.h's per-tick actions instead (the
 * same actions as full_gpu's k_run). FG_MAX_STEPS, FG_FRAME_SKIP set the
 * episode.
 */
#define FG_NO_MAIN
#include "full_gpu.cu"
#include "fg_env.h"

namespace {

typedef struct {
    int32_t steps, ticks;
    uint32_t episode;
    float ret, kills, hits, dealt, prev_nearest;
    int32_t spawns;
    uint8_t need;  /* reset before the next step */
    uint8_t from_arch; /* this episode started from an archived state */
    int32_t cum_kills; /* kills since the save, carried through the archive */
    float new_cells;
    int32_t life;
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    int32_t npc_type[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_live[TR_TICK_SIM_NPC_CAP];
} fg_world_t;

/* Totals over the run, on the device. */
typedef struct {
    unsigned long long steps, episodes, err_eps, cold_eps, fail_eps, died_eps;
    unsigned long long kills;
    unsigned long long cells, cells_full, saves, save_fail, loads, load_fail, replaced;
} fg_tot_t;
__device__ fg_tot_t fg_tot;

/* Cells: a coarse key of a world's state after a step (position in
 * cell_tiles squares, health in quarters, kills since the save up to 31).
 * The table counts every world's visits; a cell's first visit is a new
 * cell. With the archive on, a new cell's world is saved to a slot (the
 * most visited cell's slot once the archive is full) and resets start
 * from a slot with probability arch_p, slots weighted 1/sqrt(visits+1)
 * (Go-Explore's selection). */
enum { FG_CELL_CAP = 1 << 21, FG_CAND_MAX = 256, FG_REPLACE_MIN = 8 };
typedef struct {
    unsigned long long key; /* 0: empty */
    unsigned visits;
    int slot;
} fg_cell_t;
__device__ fg_cell_t *fg_cells;
__device__ unsigned fg_ncand;
__device__ int2 fg_cand[FG_CAND_MAX]; /* world, cell */

__device__ static unsigned long long fg_cell_key(const tr_tick_sim_t *s, const fg_world_t *W, int cell_tiles, int start)
{
    const tr_tick_player_t *p = &s->players[0];
    int tx = (int)((p->position.x + (float)p->width * 0.5f) / 16.0f) / cell_tiles;
    int ty = (int)((p->position.y + (float)p->height * 0.5f) / 16.0f) / cell_tiles;
    int hp = p->stat_life_max2 > 0 ? (int)(4.0f * (float)p->stat_life / (float)p->stat_life_max2) : 0;
    hp = hp < 0 ? 0 : (hp > 3 ? 3 : hp);
    int k = W->cum_kills > 31 ? 31 : W->cum_kills;
    return 1ull + ((unsigned long long)(tx & 0xffff) | ((unsigned long long)(ty & 0xffff) << 16)
                   | ((unsigned long long)hp << 32) | ((unsigned long long)k << 34)
                   | ((unsigned long long)(start & 7) << 39));
}

/* Count a visit; returns the cell's index (-1: table full) and whether it was new. */
__device__ static int fg_cell_visit(unsigned long long key, int *is_new)
{
    unsigned h = (unsigned)((key * 0x9e3779b97f4a7c15ull) >> 43) & (FG_CELL_CAP - 1);
    *is_new = 0;
    for (int k = 0; k < 256; k++, h = (h + 1) & (FG_CELL_CAP - 1)) {
        unsigned long long prev = atomicCAS(&fg_cells[h].key, 0ull, key);
        if (prev == 0ull || prev == key) {
            atomicAdd(&fg_cells[h].visits, 1u);
            if (prev == 0ull) {
                *is_new = 1;
                atomicAdd(&fg_tot.cells, 1ull);
            }
            return (int)h;
        }
    }
    atomicAdd(&fg_tot.cells_full, 1ull);
    return -1;
}

enum { FG_SITE_HIST = 1024 };
__device__ unsigned fg_site_key[FG_SITE_HIST];   /* cold site, or fail site | 0x80000000 */
__device__ unsigned fg_site_hits[FG_SITE_HIST];
/* FG_TEST_COLD=K (a test of the cold path): world i with i % K == 0 ends
 * its thread with cold site 999999 in the second tick of its 10th step. */
__device__ int fg_test_cold;

__device__ void fg_site_count(unsigned key)
{
    unsigned h = (key * 2654435761u) % FG_SITE_HIST;
    for (int k = 0; k < 64; k++, h = (h + 1) % FG_SITE_HIST) {
        unsigned prev = atomicCAS(&fg_site_key[h], 0u, key);
        if (prev == 0u || prev == key) {
            atomicAdd(&fg_site_hits[h], 1u);
            return;
        }
    }
}

__device__ static int fg_is_monster(const tr_tick_npc_t *n)
{
    return n->active && !n->town_npc && !n->friendly && n->catch_item == 0 && n->life_max > 1;
}

__device__ static float fg_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* tick_env make_action. */
__device__ static void fg_make_action(const tr_tick_sim_t *sim, const int32_t *a, tr_tick_action_t *act)
{
    const float dirs[8][2] = {
        {1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
        {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}
    };
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t aim = a[3];
    float tx = 0.0f, ty = 0.0f;
    tr_tick_action_idle(act);
    if (aim == 8) {
        float best = 1e18f;
        tx = (float)p->direction * 48.0f;
        for (int32_t i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (!fg_is_monster(n))
                continue;
            float dx = n->position.x + (float)n->width * 0.5f - cx;
            float dy = n->position.y + (float)n->height * 0.5f - cy;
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
    act->selected_item = 0;
}

__device__ static void fg_track_init(const tr_tick_sim_t *sim, fg_world_t *t)
{
    for (int32_t i = 0; i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        int on = i < sim->npc_count;
        t->npc_live[i] = on && n->active ? 1u : 0u;
        t->npc_life[i] = on ? n->life : 0;
        t->npc_type[i] = on ? n->type : 0;
    }
    t->life = sim->player_count > 0 ? sim->players[0].stat_life : 0;
}

/* tick_env track_step, plus the arena's spawn count. */
__device__ static void fg_track_step(const tr_tick_sim_t *sim, fg_world_t *t, float *dealt, float *kills, float *hits,
                                     float *taken)
{
    const tr_tick_player_t *p = &sim->players[0];
    for (int32_t i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if ((!t->npc_live[i] || n->type != t->npc_type[i]) && fg_is_monster(n))
            t->spawns++;
        if (t->npc_live[i] && !n->town_npc && !n->friendly && n->catch_item == 0) {
            if (n->active && n->type == t->npc_type[i] && n->life < t->npc_life[i]) {
                *dealt += (float)(t->npc_life[i] - n->life);
                *hits += 1.0f;
            } else if (!n->active && t->npc_life[i] > 0 && n->life <= 0) {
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

/* Nearest monster in tiles, -1 if none (the approach reward's input). */
__device__ static float fg_nearest(const tr_tick_sim_t *sim)
{
    const tr_tick_player_t *p = &sim->players[0];
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    float best = 1e9f;
    for (int32_t i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (!fg_is_monster(n))
            continue;
        float dx = n->position.x + (float)n->width * 0.5f - cx;
        float dy = n->position.y + (float)n->height * 0.5f - cy;
        float d = sqrtf(dx * dx + dy * dy);
        if (d < best)
            best = d;
    }
    return best < 1e8f ? best / 16.0f : -1.0f;
}

struct fg_tile {
    uint16_t type, wall;
    tr_liquid_t liq;
    uint8_t vis;
    tr_tile_state_t st;
};

/* tick_env observe (obs only). */
__device__ static void fg_observe(const tr_tick_sim_t *sim, float *obs)
{
    enum { GW = 21, GH = 15, NN = 6, NI = 4 };
    const tr_tick_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->ck->world;
    float cx = p->position.x + (float)p->width * 0.5f;
    float cy = p->position.y + (float)p->height * 0.5f;
    int32_t tx = (int32_t)(cx / 16.0f);
    int32_t ty = (int32_t)(cy / 16.0f);
    int o = 0;
    float best_d[NN];
    int32_t best_i[NN];
    float nearest_hostile = 1e9f, nh_dx = 0.0f, nh_dy = 0.0f;

    obs[o++] = fg_clampf(p->velocity.x / 8.0f, -2.0f, 2.0f);
    obs[o++] = fg_clampf(p->velocity.y / 8.0f, -2.0f, 2.0f);
    obs[o++] = p->stat_life_max2 > 0 ? (float)p->stat_life / (float)p->stat_life_max2 : 0.0f;
    obs[o++] = (float)p->direction;
    obs[o++] = p->velocity.y == 0.0f ? 1.0f : 0.0f;
    obs[o++] = p->item_animation > 0 ? 1.0f : 0.0f;
    obs[o++] = p->release_use_item ? 1.0f : 0.0f;
    obs[o++] = fg_clampf((float)p->item_animation / 30.0f, 0.0f, 1.0f);
    {
        int reach_slot = o;
        obs[o++] = 0.0f;
        obs[o++] = 1.0f;
        obs[o++] = p->selected_item == 0 ? 1.0f : 0.0f;
        for (int32_t i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
            const tr_tick_npc_t *n = &sim->npcs[i];
            if (!fg_is_monster(n))
                continue;
            float dx = n->position.x + (float)n->width * 0.5f - cx;
            float dy = n->position.y + (float)n->height * 0.5f - cy;
            float d = sqrtf(dx * dx + dy * dy) / 16.0f;
            if (d < 2.5f)
                obs[reach_slot] = 1.0f;
            if (d / 50.0f < obs[reach_slot + 1])
                obs[reach_slot + 1] = d / 50.0f;
        }
    }
    for (int32_t j = 0; j < GH; j++) {
        for (int32_t i = 0; i < GW; i++) {
            int32_t x = tx - GW / 2 + i;
            int32_t y = ty - GH / 2 + j;
            float v = 0.0f;
            if (x < 0 || y < 0 || x >= w->width || y >= w->height) {
                v = 1.0f;
            } else {
                fg_tile t;
                memset(&t, 0, sizeof(t));
#ifdef __CUDA_ARCH__
                TG_TILE_LOAD(w, tr_tile_id(w, x, y), &t);
#endif
                if (t.st.bits & TR_STATE_ACTIVE) {
                    if (t.type < 699 && sim->world.tile_solid[t.type])
                        v = sim->world.tile_solid_top[t.type] ? 0.5f : 1.0f;
                    else
                        v = 0.1f;
                } else if (t.liq.amount > 0) {
                    v = -0.5f;
                }
            }
            obs[o++] = v;
        }
    }
    for (int k = 0; k < NN; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (int32_t i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        if (!n->active)
            continue;
        float dx = n->position.x + (float)n->width * 0.5f - cx;
        float dy = n->position.y + (float)n->height * 0.5f - cy;
        float d = sqrtf(dx * dx + dy * dy);
        if (fg_is_monster(n) && d < nearest_hostile) {
            nearest_hostile = d;
            nh_dx = dx;
            nh_dy = dy;
        }
        for (int k = 0; k < NN; k++) {
            if (d < best_d[k]) {
                for (int m = NN - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (int k = 0; k < NN; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_npc_t *n = &sim->npcs[best_i[k]];
            obs[o++] = (n->position.x + (float)n->width * 0.5f - cx) / 800.0f;
            obs[o++] = (n->position.y + (float)n->height * 0.5f - cy) / 800.0f;
            obs[o++] = n->life_max > 0 ? (float)n->life / (float)n->life_max : 0.0f;
            obs[o++] = fg_is_monster(n) ? 1.0f : 0.0f;
            obs[o++] = 1.0f;
        } else {
            for (int q = 0; q < 5; q++)
                obs[o++] = 0.0f;
        }
    }
    for (int k = 0; k < NI; k++) {
        best_d[k] = 1e9f;
        best_i[k] = -1;
    }
    for (int32_t i = 0; i < sim->item_count && i < TR_TICK_SIM_ITEM_CAP; i++) {
        const tr_tick_item_t *it = &sim->items[i];
        if (!it->active)
            continue;
        float dx = it->position.x - cx;
        float dy = it->position.y - cy;
        float d = sqrtf(dx * dx + dy * dy);
        for (int k = 0; k < NI; k++) {
            if (d < best_d[k]) {
                for (int m = NI - 1; m > k; m--) {
                    best_d[m] = best_d[m - 1];
                    best_i[m] = best_i[m - 1];
                }
                best_d[k] = d;
                best_i[k] = i;
                break;
            }
        }
    }
    for (int k = 0; k < NI; k++) {
        if (best_i[k] >= 0 && best_d[k] < 800.0f) {
            const tr_tick_item_t *it = &sim->items[best_i[k]];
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
    {
        float coins = 0, gel = 0, dirt = 0, stone = 0, wood = 0;
        for (int k = 0; k < 59; k++) {
            const tr_tick_item_t *it = &p->inventory[k];
            if (it->type <= 0 || it->stack <= 0)
                continue;
            float s = (float)it->stack;
            switch (it->type) {
            case 71: coins += s; break;
            case 72: coins += s * 100.0f; break;
            case 73: coins += s * 10000.0f; break;
            case 74: coins += s * 1000000.0f; break;
            case 23: gel += s; break;
            case 2: dirt += s; break;
            case 3: stone += s; break;
            case 9: wood += s; break;
            default: break;
            }
        }
        obs[o++] = gel / (gel + 20.0f);
        obs[o++] = dirt / (dirt + 50.0f);
        obs[o++] = stone / (stone + 50.0f);
        obs[o++] = wood / (wood + 50.0f);
        obs[o++] = coins / (coins + 1000.0f);
    }
    obs[o++] = nearest_hostile < 1e8f ? fg_clampf(nh_dx / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? fg_clampf(nh_dy / 1600.0f, -4.0f, 4.0f) : 0.0f;
    obs[o++] = nearest_hostile < 1e8f ? 1.0f : 0.0f;
    if (o != FG_OBS)
        tg_cold(9u); /* layout drift: never reached with FG_OBS from fg_env.h */
}

__device__ static void fg_log_episode(fg_log_t *L, const fg_world_t *W, int err, int cold, int died)
{
    float steps = (float)(W->steps > 0 ? W->steps : 1);
    L->score += W->kills;
    L->perf += W->kills * 1000.0f / steps;
    L->episode_return += W->ret;
    L->episode_length += (float)W->steps;
    L->hits += W->hits;
    L->dealt += W->dealt;
    L->err_rate += (float)err;
    L->cold_rate += (float)cold;
    L->died += (float)died;
    L->spawns += (float)W->spawns;
    L->new_cells += W->new_cells;
    L->from_arch += (float)W->from_arch;
    L->n += 1.0f;
    atomicAdd(&fg_tot.episodes, 1ull);
    atomicAdd(&fg_tot.kills, (unsigned long long)W->kills);
    if (err)
        atomicAdd(&fg_tot.err_eps, 1ull);
    if (cold)
        atomicAdd(&fg_tot.cold_eps, 1ull);
    if (err && !cold)
        atomicAdd(&fg_tot.fail_eps, 1ull);
    if (died)
        atomicAdd(&fg_tot.died_eps, 1ull);
}

struct fg_args {
    tr_tick_sim_t *const *sims;
    int n;
    fg_cfg_t cfg;
    fg_world_t *worlds;
    uint8_t *need;      /* per world: reset before its next step */
    char *log_base;
    size_t log_stride;
    int scripted;       /* fp_action.h actions (fg_bench) */
    /* State archive (cfg.arch_slots > 0). */
    int32_t *slot_of;   /* per world: save to this slot after the step, -1 none */
    int32_t *slot_for;  /* per world: reset from this slot, -1 the save */
    uint8_t *bad;       /* per world: the restore failed, reset from the save */
    uint8_t *need_t;    /* per world: reset from the save */
    int32_t *slot_cell; /* per slot: its cell, -1 empty */
    int32_t *slot_kills;/* per slot: cum_kills of the saved world */
    float *cdf;         /* per slot: selection weights, summed */
};

__device__ static fg_log_t *fg_log(const fg_args &A, int i)
{
    return (fg_log_t *)(A.log_base + (size_t)i * A.log_stride);
}

/* One step of every world: frame_skip ticks with the world's action, the
 * tracker, reward and done. A world that goes cold exits its thread inside
 * the tick (tg_cold); k_post ends its episode. */
__global__ void k_step(fg_args A, const float *actions, float *obs, float *rewards, float *terminals)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= A.n)
        return;
    fg_world_t *W = &A.worlds[i];
    tr_tick_sim_t *s = A.sims[i];
    const fg_cfg_t &c = A.cfg;
    int32_t a[4];
    if (c.random_actions) {
        uint32_t h = fp_hash((uint32_t)i ^ (c.seed * 0x85ebca6bu), W->episode * 100003u + (uint32_t)W->steps);
        a[0] = (int32_t)(h % 3u);
        a[1] = (int32_t)((h >> 8) % 2u);
        a[2] = (int32_t)((h >> 12) % 2u);
        a[3] = (int32_t)((h >> 16) % 9u);
    } else {
        for (int k = 0; k < 4; k++)
            a[k] = (int32_t)actions[(size_t)i * FG_ATNS + k];
    }
    float dealt = 0.0f, kills = 0.0f, hits = 0.0f, taken = 0.0f;
    int err = 0, dead = 0;
    for (int k = 0; k < c.frame_skip; k++) {
        tr_tick_action_t act;
        if (A.scripted) {
            tr_tick_action_idle(&act);
            FP_SET_ACTION(&act, i, W->ticks);
        } else {
            fg_make_action(s, a, &act);
        }
        /* full_gpu k_run's tick (the parity-checked order). */
        int rc = tr_client_frame_before_tick(s, 0);
        if (rc == TR_TICK_OK)
            rc = tr_tick_apply_action(s, &act);
        if (rc == TR_TICK_OK) {
            tr_client_frame_after_action(s, act.mouse_left || act.use, act.mouse_right || act.interact);
            rc = tr_tick_run_in_world(s);
        }
        W->ticks++;
        if (fg_test_cold && i % fg_test_cold == 0 && W->steps == 9 && k == 1)
            tg_cold(999999u);
        if (rc != TR_TICK_OK) {
            err = 1;
            break;
        }
        fg_track_step(s, W, &dealt, &kills, &hits, &taken);
        if (s->players[0].dead || s->players[0].stat_life <= 0) {
            dead = 1;
            break;
        }
    }
    W->steps++;
    float near = fg_nearest(s), approach = 0.0f;
    if (near >= 0.0f && W->prev_nearest >= 0.0f)
        approach = fg_clampf(W->prev_nearest - near, -3.0f, 3.0f);
    W->prev_nearest = near;
    float r = c.r_kill * kills + c.r_dealt * dealt + c.r_hit * hits + c.r_approach * approach - c.r_err * (float)err
              - c.r_taken * taken - 2.0f * (float)dead;
    W->kills += kills;
    W->cum_kills += (int32_t)kills;
    W->hits += hits;
    W->dealt += dealt;
    if (!err && !dead) {
        int is_new = 0;
        int cell = fg_cell_visit(fg_cell_key(s, W, c.cell_tiles, tg_start_of ? tg_start_of[i] : 0), &is_new);
        if (is_new) {
            W->new_cells += 1.0f;
            r += c.r_cell;
            if (c.arch_slots > 0 && (c.arch_any || c.liquid_off || !tg_lq.sync || tg_lq.sync[i])) {
                unsigned q = atomicAdd(&fg_ncand, 1u);
                if (q < FG_CAND_MAX)
                    fg_cand[q] = make_int2(i, cell);
            }
        }
    }
    W->ret += r;
    rewards[i] = r;
    atomicAdd(&fg_tot.steps, 1ull);
    if (err || dead || W->steps >= c.max_steps) {
        terminals[i] = 1.0f;
        if (err)
            fg_site_count(0x80000000u | (unsigned)tg_fail_site[i]);
        fg_log_episode(fg_log(A, i), W, err, 0, dead);
        A.need[i] = 1;
    } else {
        terminals[i] = 0.0f;
        fg_observe(s, obs + (size_t)i * FG_OBS);
    }
}

/* Worlds whose thread ended in a cold site this step: the episode ends as
 * an error (no tracker update for the partial step). */
__global__ void k_post(fg_args A, float *rewards, float *terminals)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= A.n || A.need[i] || !tg_cold_site[i])
        return;
    fg_world_t *W = &A.worlds[i];
    W->steps++;
    float r = -A.cfg.r_err;
    W->ret += r;
    rewards[i] = r;
    terminals[i] = 1.0f;
    fg_site_count((unsigned)tg_cold_site[i]);
    atomicAdd(&fg_tot.steps, 1ull);
    fg_log_episode(fg_log(A, i), W, 1, 1, 0);
    A.need[i] = 1;
}

/* After the device reset: the new episode's tracker and first observation. */
__global__ void k_begin(fg_args A, float *obs)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= A.n || !A.need[i])
        return;
    fg_world_t *W = &A.worlds[i];
    tr_tick_sim_t *s = A.sims[i];
    W->steps = 0;
    W->ticks = 0;
    W->ret = W->kills = W->hits = W->dealt = W->new_cells = 0.0f;
    W->spawns = 0;
    W->from_arch = 0;
    W->cum_kills = 0;
    if (A.slot_for && A.slot_for[i] >= 0) {
        if (!A.bad[i]) {
            W->from_arch = 1;
            W->cum_kills = A.slot_kills[A.slot_for[i]];
        }
        A.slot_for[i] = -1;
        A.bad[i] = 0;
    }
    fg_track_init(s, W);
    W->prev_nearest = fg_nearest(s);
    fg_observe(s, obs + (size_t)i * FG_OBS);
    A.need[i] = 0;
}

__global__ void k_next_episode(fg_world_t *worlds, const uint8_t *need, uint32_t *episode, int n)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n && need[i]) {
        worlds[i].episode++;
        episode[i] = worlds[i].episode;
    }
}

/* After the step: give the step's new cells archive slots, in order. A
 * free slot first; once the archive is full, the slot of the most
 * visited cell if it has FG_REPLACE_MIN visits or more. One block. */
__global__ void k_admit(fg_args A)
{
    __shared__ unsigned best_v[256];
    __shared__ int best_s[256];
    __shared__ int used;
    unsigned nc = fg_ncand < FG_CAND_MAX ? fg_ncand : FG_CAND_MAX;
    int K = A.cfg.arch_slots;
    for (unsigned q = 0; q < nc; q++) {
        int w = fg_cand[q].x, cell = fg_cand[q].y;
        unsigned bv = 0;
        int bs = -1;
        if (threadIdx.x == 0)
            used = 0;
        __syncthreads();
        for (int k = threadIdx.x; k < K; k += blockDim.x) {
            int c = A.slot_cell[k];
            if (c < 0) {
                bs = k;
                bv = 0xffffffffu; /* a free slot beats any cell */
                break;
            }
            unsigned v = fg_cells[c].visits;
            if (bs < 0 || v > bv) {
                bv = v;
                bs = k;
            }
        }
        best_v[threadIdx.x] = bv;
        best_s[threadIdx.x] = bs;
        __syncthreads();
        if (threadIdx.x == 0) {
            unsigned v = 0;
            int s = -1;
            for (int t = 0; t < (int)blockDim.x; t++)
                if (best_s[t] >= 0 && (s < 0 || best_v[t] > v || (best_v[t] == v && best_s[t] < s))) {
                    v = best_v[t];
                    s = best_s[t];
                }
            if (s >= 0 && cell >= 0 && A.slot_of[w] < 0 && (v == 0xffffffffu || v >= FG_REPLACE_MIN)) {
                int old = A.slot_cell[s];
                if (old >= 0) {
                    fg_cells[old].slot = -1;
                    atomicAdd(&fg_tot.replaced, 1ull);
                }
                A.slot_cell[s] = cell;
                fg_cells[cell].slot = s;
                A.slot_kills[s] = A.worlds[w].cum_kills;
                A.slot_of[w] = s;
                atomicAdd(&fg_tot.saves, 1ull);
            }
        }
        __syncthreads();
    }
    if (threadIdx.x == 0)
        fg_ncand = 0;
}

/* After the saves: clear the save marks. */
__global__ void k_saved(fg_args A, const fg_slot_hdr_t *hdr)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= A.n || A.slot_of[i] < 0)
        return;
    int s = A.slot_of[i];
    if (!hdr[s].ok) {
        /* did not fit: the slot is empty again */
        if (A.slot_cell[s] >= 0)
            fg_cells[A.slot_cell[s]].slot = -1;
        A.slot_cell[s] = -1;
        atomicAdd(&fg_tot.save_fail, 1ull);
    }
    A.slot_of[i] = -1;
}

/* Selection weights over the slots (one block, serial: K is small). */
__global__ void k_select_cdf(fg_args A, const fg_slot_hdr_t *hdr)
{
    if (threadIdx.x != 0)
        return;
    float acc = 0.0f;
    for (int k = 0; k < A.cfg.arch_slots; k++) {
        int c = A.slot_cell[k];
        if (c >= 0 && hdr[k].ok && hdr[k].src >= 0)
            acc += rsqrtf((float)fg_cells[c].visits + 1.0f);
        A.cdf[k] = acc;
    }
}

/* Each world being reset: an archived slot with probability arch_p. */
__global__ void k_assign(fg_args A, const uint32_t *episode)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= A.n)
        return;
    A.slot_for[i] = -1;
    A.need_t[i] = A.need[i];
    int K = A.cfg.arch_slots;
    if (!A.need[i] || K <= 0 || A.cdf[K - 1] <= 0.0f)
        return;
    uint32_t h = fp_hash((uint32_t)i ^ (A.cfg.seed * 0x27d4eb2fu), episode[i] * 7919u + 17u);
    if ((float)(h >> 8) * (1.0f / 16777216.0f) >= A.cfg.arch_p)
        return;
    float u = (float)(fp_hash(h, 0x51u) >> 8) * (1.0f / 16777216.0f) * A.cdf[K - 1];
    int a = 0, b = K - 1;
    while (a < b) {
        int m = (a + b) / 2;
        if (A.cdf[m] <= u)
            a = m + 1;
        else
            b = m;
    }
    A.slot_for[i] = a;
    A.need_t[i] = 0;
    atomicAdd(&fg_tot.loads, 1ull);
}

/* Each world reset from a save: its start, uniform over the starts. */
__global__ void k_pick_start(const uint8_t *need, int32_t *start_of, const uint32_t *episode, uint32_t seed, int n,
                             int nstarts)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n && need[i])
        start_of[i] = (int32_t)(fp_hash((uint32_t)i ^ (seed * 0x165667b1u), episode[i] * 31u + 5u) % (uint32_t)nstarts);
}

/* Restores that failed go back to the template reset. */
__global__ void k_load_bad(fg_args A)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < A.n && A.slot_for && A.slot_for[i] >= 0 && A.bad[i]) {
        A.need_t[i] = 1;
        atomicAdd(&fg_tot.load_fail, 1ull);
    }
}

struct fg_state {
    Blob bl;
    Dev d;
    fg_reset_t R;
    fg_args A;
    uint32_t *episode;
    int bs;
    char *env_pool;
    size_t env_pool_bytes;
    unsigned char *tree_pristine; /* device copy of the shared tree, checked at close */
    fg_arch_t arch;
    std::vector<Blob> xs;         /* starts 1, 2, ... */
    int32_t *start_of;            /* per world (device) */
} *g_fg;

} // namespace

int fg_create(const char *blob, int n, const fg_cfg_t *cfg, char *log_base, size_t log_stride)
{
    g_fg = new fg_state();
    fg_state &S = *g_fg;
    load_blob(blob, S.bl);
    if (cfg->liquid_off)
        blob_liquid_off(S.bl);
    load_starts(cfg->starts, S.xs, cfg->liquid_off);
    fg_starts_stride(S.xs);
    size_t stack_kb = getenv("FP_STACK_KB") ? (size_t)atoi(getenv("FP_STACK_KB")) : 16;
    CK(cudaDeviceSetLimit(cudaLimitStackSize, stack_kb * 1024));
    size_t heap_mb = getenv("FP_HEAP_MB") ? (size_t)atoi(getenv("FP_HEAP_MB")) : 64 + ((size_t)n * 192 >> 10);
    CK(cudaDeviceSetLimit(cudaLimitMallocHeapSize, heap_mb << 20));
    int32_t *d_cold, *d_fail;
    CK(cudaMalloc((void **)&d_cold, sizeof(int32_t) * n));
    CK(cudaMalloc((void **)&d_fail, sizeof(int32_t) * n));
    CK(cudaMemset(d_cold, 0, sizeof(int32_t) * n));
    CK(cudaMemset(d_fail, 0, sizeof(int32_t) * n));
    CK(cudaMemcpyToSymbol(tg_cold_site, &d_cold, sizeof(d_cold)));
    CK(cudaMemcpyToSymbol(tg_fail_site, &d_fail, sizeof(d_fail)));
    int zero = 0;
    CK(cudaMemcpyToSymbol(tg_census_on, &zero, sizeof(zero)));
    int test_cold = getenv("FG_TEST_COLD") ? atoi(getenv("FG_TEST_COLD")) : 0;
    CK(cudaMemcpyToSymbol(fg_test_cold, &test_cold, sizeof(test_cold)));
    fg_env_pool(n, &S.env_pool, &S.env_pool_bytes);
    fg_liquid_setup(S.bl, S.d, n);
    upload(S.bl, n, 0, S.d, 1);
    S.R = fg_reset_setup(S.bl, S.d, n, getenv("FP_SCENE_CACHE") ? atoi(getenv("FP_SCENE_CACHE")) : 1);
    S.start_of = nullptr;
    if (!S.xs.empty()) {
        fg_starts_setup(S.bl, S.d, S.R, S.xs);
        CK(cudaMalloc((void **)&S.start_of, sizeof(int32_t) * (size_t)n));
        CK(cudaMemset(S.start_of, 0, sizeof(int32_t) * (size_t)n));
        CK(cudaMemcpyToSymbol(tg_start_of, &S.start_of, sizeof(S.start_of)));
        fprintf(stderr, "fg_env: %d starts (the blob and %s)\n", S.R.nstarts, cfg->starts);
    }
    S.bs = getenv("FP_BS") ? atoi(getenv("FP_BS")) : 4;
    memset(&S.A, 0, sizeof(S.A));
    S.A.sims = S.d.sims;
    S.A.n = n;
    S.A.cfg = *cfg;
    CK(cudaMalloc((void **)&S.A.worlds, sizeof(fg_world_t) * (size_t)n));
    CK(cudaMemset(S.A.worlds, 0, sizeof(fg_world_t) * (size_t)n));
    CK(cudaMalloc((void **)&S.A.need, (size_t)n));
    CK(cudaMalloc((void **)&S.episode, sizeof(uint32_t) * (size_t)n));
    CK(cudaMemset(S.episode, 0, sizeof(uint32_t) * (size_t)n));
    S.A.log_base = log_base;
    S.A.log_stride = log_stride;
    S.A.scripted = getenv("FG_SCRIPTED") ? atoi(getenv("FG_SCRIPTED")) : 0;
    if (S.A.cfg.cell_tiles <= 0)
        S.A.cfg.cell_tiles = 8;
    {
        fg_cell_t *cells;
        CK(cudaMalloc((void **)&cells, sizeof(fg_cell_t) * FG_CELL_CAP));
        CK(cudaMemset(cells, 0, sizeof(fg_cell_t) * FG_CELL_CAP));
        CK(cudaMemcpyToSymbol(fg_cells, &cells, sizeof(cells)));
    }
    if (S.A.cfg.arch_slots > 0) {
        int K = S.A.cfg.arch_slots;
        S.arch = fg_arch_setup(S.R, K);
        CK(cudaMalloc((void **)&S.A.slot_of, sizeof(int32_t) * (size_t)n));
        CK(cudaMemset(S.A.slot_of, 0xff, sizeof(int32_t) * (size_t)n));
        CK(cudaMalloc((void **)&S.A.slot_for, sizeof(int32_t) * (size_t)n));
        CK(cudaMemset(S.A.slot_for, 0xff, sizeof(int32_t) * (size_t)n));
        CK(cudaMalloc((void **)&S.A.bad, (size_t)n));
        CK(cudaMemset(S.A.bad, 0, (size_t)n));
        CK(cudaMalloc((void **)&S.A.slot_cell, sizeof(int32_t) * (size_t)K));
        CK(cudaMemset(S.A.slot_cell, 0xff, sizeof(int32_t) * (size_t)K));
        CK(cudaMalloc((void **)&S.A.slot_kills, sizeof(int32_t) * (size_t)K));
        CK(cudaMemset(S.A.slot_kills, 0, sizeof(int32_t) * (size_t)K));
        CK(cudaMalloc((void **)&S.A.cdf, sizeof(float) * (size_t)K));
        CK(cudaMemset(S.A.cdf, 0, sizeof(float) * (size_t)K));
        fprintf(stderr, "fg_env: state archive of %d slots, %zu KB each (%zu MB), arch_p %.2f, cells of %d tiles\n",
                K, S.arch.slot_bytes >> 10, (S.arch.slot_bytes * (size_t)K) >> 20, S.A.cfg.arch_p,
                S.A.cfg.cell_tiles);
    }
    CK(cudaMalloc((void **)&S.A.need_t, (size_t)n));
    {
        /* Fill every world (upload was lazy): the device reset from the
         * templates. fg_reset reseeds them per episode. */
        CK(cudaMemset(S.A.need_t, 1, (size_t)n));
        fg_reset_launch(S.R, S.d, n, S.A.need_t, 0, 0, nullptr, S.bs, 0);
        CK(cudaDeviceSynchronize());
    }
    CK(cudaMalloc((void **)&S.tree_pristine, S.bl.arena.size()));
    CK(cudaMemcpy(S.tree_pristine, S.d.shared, S.bl.arena.size(), cudaMemcpyDeviceToDevice));
    size_t fr = 0, tot = 0;
    CK(cudaMemGetInfo(&fr, &tot));
    fprintf(stderr, "fg_env: %d worlds, %zu MB of %zu MB device memory used after setup, %zu B per world state\n", n,
            (tot - fr) >> 20, tot >> 20, sizeof(fg_world_t));
    return 0;
}

/* Reset the flagged worlds: next episode number, device reset, first obs. */
static void fg_reset_flagged(cudaStream_t st, float *obs)
{
    fg_state &S = *g_fg;
    int n = S.A.n;
    k_next_episode<<<(n + 255) / 256, 256, 0, st>>>(S.A.worlds, S.A.need, S.episode, n);
    if (S.A.cfg.arch_slots > 0) {
        k_select_cdf<<<1, 32, 0, st>>>(S.A, S.arch.hdr);
        k_assign<<<(n + 255) / 256, 256, 0, st>>>(S.A, S.episode);
        fg_arch_load(S.R, S.arch, S.d, n, S.A.slot_for, S.A.bad, (int)S.A.cfg.seed, 1, S.episode, S.bs, st);
        k_load_bad<<<(n + 255) / 256, 256, 0, st>>>(S.A);
        if (S.start_of)
            k_pick_start<<<(n + 255) / 256, 256, 0, st>>>(S.A.need_t, S.start_of, S.episode, S.A.cfg.seed, n,
                                                          S.R.nstarts);
        fg_reset_launch(S.R, S.d, n, S.A.need_t, (int)S.A.cfg.seed, 1, S.episode, S.bs, st);
    } else {
        if (S.start_of)
            k_pick_start<<<(n + 255) / 256, 256, 0, st>>>(S.A.need, S.start_of, S.episode, S.A.cfg.seed, n,
                                                          S.R.nstarts);
        fg_reset_launch(S.R, S.d, n, S.A.need, (int)S.A.cfg.seed, 1, S.episode, S.bs, st);
    }
    k_begin<<<(n + S.bs - 1) / S.bs, S.bs, 0, st>>>(S.A, obs);
}

void fg_reset(cudaStream_t st, float *obs, float *rewards, float *terminals)
{
    fg_state &S = *g_fg;
    int n = S.A.n;
    CK(cudaMemsetAsync(S.A.need, 1, (size_t)n, st));
    fg_reset_flagged(st, obs);
    CK(cudaMemsetAsync(rewards, 0, sizeof(float) * (size_t)n, st));
    CK(cudaMemsetAsync(terminals, 0, sizeof(float) * (size_t)n, st));
    CK(cudaGetLastError());
}

void fg_step(cudaStream_t st, const float *actions, float *obs, float *rewards, float *terminals)
{
    fg_state &S = *g_fg;
    int n = S.A.n;
    k_step<<<(n + S.bs - 1) / S.bs, S.bs, 0, st>>>(S.A, actions, obs, rewards, terminals);
    k_post<<<(n + 255) / 256, 256, 0, st>>>(S.A, rewards, terminals);
    if (S.A.cfg.arch_slots > 0) {
        k_admit<<<1, 256, 0, st>>>(S.A);
        fg_arch_save(S.R, S.arch, S.d, n, S.A.slot_of, st);
        k_saved<<<(n + 255) / 256, 256, 0, st>>>(S.A, S.arch.hdr);
    }
    fg_reset_flagged(st, obs);
}

void fg_report(FILE *f)
{
    fg_state &S = *g_fg;
    fg_tot_t t;
    CK(cudaDeviceSynchronize());
    CK(cudaMemcpyFromSymbol(&t, fg_tot, sizeof(t)));
    fprintf(f, "fg_env: %llu steps, %llu episodes, %llu kills; episodes ended by error %llu (cold %llu, fail-closed %llu), "
               "died %llu\n", t.steps, t.episodes, t.kills, t.err_eps, t.cold_eps, t.fail_eps, t.died_eps);
    fprintf(f, "fg_env: cells %llu reached (%llu visits found the table full); archive saves %llu (%llu did not fit, "
               "%llu replaced a slot), episodes from the archive %llu (%llu restores failed)\n", t.cells, t.cells_full,
            t.saves, t.save_fail, t.replaced, t.loads, t.load_fail);
    if (S.d.lq.sync) {
        std::vector<uint8_t> sy(S.A.n);
        CK(cudaMemcpy(sy.data(), S.d.lq.sync, (size_t)S.A.n, cudaMemcpyDeviceToHost));
        int fol = 0;
        for (auto v : sy)
            fol += v;
        fprintf(f, "fg_env: %d of %d worlds follow the shared liquid reference now\n", fol, S.A.n);
    }
    std::vector<unsigned> keys(FG_SITE_HIST), hits(FG_SITE_HIST);
    CK(cudaMemcpyFromSymbol(keys.data(), fg_site_key, sizeof(unsigned) * FG_SITE_HIST));
    CK(cudaMemcpyFromSymbol(hits.data(), fg_site_hits, sizeof(unsigned) * FG_SITE_HIST));
    auto names = cold_names(getenv("FG_COLD_SITES") ? getenv("FG_COLD_SITES") : "gen/cold_sites.txt");
    std::vector<std::pair<unsigned, unsigned>> v;
    for (int k = 0; k < FG_SITE_HIST; k++)
        if (keys[k])
            v.push_back({hits[k], keys[k]});
    std::sort(v.rbegin(), v.rend());
    for (auto &x : v) {
        if (x.second & 0x80000000u) {
            unsigned site = x.second & 0x7fffffffu;
            fprintf(f, "fg_env: fail %8u episodes  site %u (unit %u line %u)\n", x.first, site, site / 100000,
                    site % 100000);
        } else {
            fprintf(f, "fg_env: cold %8u episodes  site %u %s\n", x.first, x.second, names[(int)x.second].c_str());
        }
    }
    /* Fail closed: a write to a piece every world shares. */
    std::vector<uint8_t> now(S.bl.arena.size()), was(S.bl.arena.size());
    CK(cudaMemcpy(now.data(), S.d.shared, now.size(), cudaMemcpyDeviceToHost));
    CK(cudaMemcpy(was.data(), S.tree_pristine, was.size(), cudaMemcpyDeviceToHost));
    if (memcmp(now.data(), was.data(), now.size()) != 0) {
        size_t k = 0;
        while (now[k] == was[k])
            k++;
        fprintf(f, "fg_env: SHARED TREE WRITTEN at arena offset %zu: worlds were not independent\n", k);
    } else if (!fg_starts_check(f)) {
        fprintf(f, "fg_env: shared tree unchanged%s\n", S.xs.empty() ? "" : " (every start's)");
    }
    {
        /* Changed tiles per world now (records, liquid-only slots). */
        std::vector<tg_tiles_t> tt(S.A.n);
        CK(cudaMemcpy(tt.data(), S.d.d_tiles, sizeof(tg_tiles_t) * (size_t)S.A.n, cudaMemcpyDeviceToHost));
        double sn = 0, sl = 0;
        uint32_t mn = 0, ml = 0;
        for (auto &t : tt) {
            sn += t.n;
            sl += t.ln;
            mn = std::max(mn, t.n);
            ml = std::max(ml, t.ln);
        }
        fprintf(f, "fg_env: changed tiles per world now: records mean %.0f max %u, liquid slots mean %.0f max %u\n",
                sn / S.A.n, mn, sl / S.A.n, ml);
    }
    {
        /* Worlds at night now (night ticks cost about 3x a day tick). */
        int night = 0;
        for (int i = 0; i < S.A.n; i++) {
            uint8_t day;
            CK(cudaMemcpy(&day, (const uint8_t *)S.d.simp[i] + offsetof(tr_tick_sim_t, world.day_time), 1,
                          cudaMemcpyDeviceToHost));
            night += !day;
        }
        fprintf(f, "fg_env: worlds at night now %d of %d\n", night, S.A.n);
    }
    if (S.start_of) {
        std::vector<int32_t> so(S.A.n);
        CK(cudaMemcpy(so.data(), S.start_of, sizeof(int32_t) * (size_t)S.A.n, cudaMemcpyDeviceToHost));
        std::vector<int> cnt(S.R.nstarts, 0);
        for (auto v : so)
            if (v >= 0 && v < S.R.nstarts)
                cnt[v]++;
        fprintf(f, "fg_env: worlds by start now:");
        for (int k = 0; k < S.R.nstarts; k++)
            fprintf(f, " %d", cnt[k]);
        fprintf(f, "\n");
    }
}

void fg_close(void)
{
    if (g_fg)
        fg_report(stderr);
}

#ifdef FG_ENV_MAIN
__global__ void k_rand_actions(float *a, int n, uint32_t step)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    uint32_t h = fp_hash((uint32_t)i, step);
    a[(size_t)i * FG_ATNS + 0] = (float)(h % 3u);
    a[(size_t)i * FG_ATNS + 1] = (float)((h >> 8) % 2u);
    a[(size_t)i * FG_ATNS + 2] = (float)((h >> 12) % 2u);
    a[(size_t)i * FG_ATNS + 3] = (float)((h >> 16) % 9u);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: fg_bench BLOB [worlds] [steps] [random 0/1]\n");
        return 2;
    }
    int n = argc > 2 ? atoi(argv[2]) : 64;
    int steps = argc > 3 ? atoi(argv[3]) : 100;
    fg_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.max_steps = getenv("FG_MAX_STEPS") ? atoi(getenv("FG_MAX_STEPS")) : 250;
    cfg.frame_skip = getenv("FG_FRAME_SKIP") ? atoi(getenv("FG_FRAME_SKIP")) : 4;
    cfg.seed = 1;
    cfg.random_actions = argc > 4 ? atoi(argv[4]) : 1;
    cfg.r_kill = 1.0f;
    cfg.r_dealt = 0.1f;
    cfg.r_hit = 0.3f;
    cfg.r_approach = 0.1f;
    cfg.r_err = 1.0f;
    cfg.arch_slots = getenv("FG_ARCH_SLOTS") ? atoi(getenv("FG_ARCH_SLOTS")) : 0;
    cfg.arch_p = getenv("FG_ARCH_P") ? (float)atof(getenv("FG_ARCH_P")) : 0.5f;
    cfg.cell_tiles = getenv("FG_CELL_TILES") ? atoi(getenv("FG_CELL_TILES")) : 8;
    cfg.arch_any = getenv("FG_ARCH_ANY") ? atoi(getenv("FG_ARCH_ANY")) : 0;
    cfg.liquid_off = getenv("FG_LIQUID_OFF") ? atoi(getenv("FG_LIQUID_OFF")) : 0;
    cfg.starts = getenv("FG_STARTS");
    fg_log_t *logs;
    float *obs, *act, *rew, *term;
    CK(cudaMalloc((void **)&logs, sizeof(fg_log_t) * (size_t)n));
    CK(cudaMemset(logs, 0, sizeof(fg_log_t) * (size_t)n));
    CK(cudaMalloc((void **)&obs, sizeof(float) * FG_OBS * (size_t)n));
    CK(cudaMalloc((void **)&act, sizeof(float) * FG_ATNS * (size_t)n));
    CK(cudaMalloc((void **)&rew, sizeof(float) * (size_t)n));
    CK(cudaMalloc((void **)&term, sizeof(float) * (size_t)n));
    fg_create(argv[1], n, &cfg, (char *)logs, sizeof(fg_log_t));
    cudaStream_t st;
    CK(cudaStreamCreate(&st));
    cudaEvent_t e0, e1;
    cudaEventCreate(&e0);
    cudaEventCreate(&e1);
    cudaEventRecord(e0, st);
    fg_reset(st, obs, rew, term);
    cudaEventRecord(e1, st);
    CK(cudaStreamSynchronize(st));
    float ms = 0;
    cudaEventElapsedTime(&ms, e0, e1);
    printf("reset of %d worlds: %.1f ms\n", n, ms);
    cudaEventRecord(e0, st);
    for (int t = 0; t < steps; t++) {
        k_rand_actions<<<(n + 255) / 256, 256, 0, st>>>(act, n, (uint32_t)t);
        fg_step(st, act, obs, rew, term);
    }
    cudaEventRecord(e1, st);
    CK(cudaStreamSynchronize(st));
    CK(cudaGetLastError());
    cudaEventElapsedTime(&ms, e0, e1);
    printf("%d worlds x %d steps x %d ticks: %.1f ms, %.0f steps/s, %.0f world-ticks/s\n", n, steps, cfg.frame_skip, ms,
           (double)n * steps / (ms / 1000.0), (double)n * steps * cfg.frame_skip / (ms / 1000.0));
    {
        std::vector<fg_log_t> h(n);
        CK(cudaMemcpy(h.data(), logs, sizeof(fg_log_t) * (size_t)n, cudaMemcpyDeviceToHost));
        fg_log_t a;
        memset(&a, 0, sizeof(a));
        for (auto &x : h) {
            float *p = (float *)&x, *q = (float *)&a;
            for (size_t k = 0; k < sizeof(a) / sizeof(float); k++)
                q[k] += p[k];
        }
        if (a.n > 0)
            printf("episodes %.0f: kills/episode %.3f, kills per 1000 steps %.3f, return %.3f, length %.1f, "
                   "error rate %.4f (cold %.4f), died %.4f, spawns %.2f, new cells %.3f, from archive %.3f\n", a.n,
                   a.score / a.n, a.perf / a.n, a.episode_return / a.n, a.episode_length / a.n, a.err_rate / a.n,
                   a.cold_rate / a.n, a.died / a.n, a.spawns / a.n, a.new_cells / a.n, a.from_arch / a.n);
    }
    {
        /* A look at world 0's first observation values. */
        std::vector<float> o(FG_OBS);
        CK(cudaMemcpy(o.data(), obs, sizeof(float) * FG_OBS, cudaMemcpyDeviceToHost));
        printf("obs[0]: head");
        for (int k = 0; k < 11; k++)
            printf(" %.3f", o[k]);
        int solid = 0;
        for (int k = 11; k < 11 + 315; k++)
            solid += o[k] == 1.0f;
        printf(" | grid solid %d of 315 | tail", solid);
        for (int k = 326; k < FG_OBS; k++)
            printf(" %.2f", o[k]);
        printf("\n");
    }
    fg_report(stdout);
    return 0;
}
#endif
