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
    int32_t life;
    int32_t npc_life[TR_TICK_SIM_NPC_CAP];
    int32_t npc_type[TR_TICK_SIM_NPC_CAP];
    uint8_t npc_live[TR_TICK_SIM_NPC_CAP];
} fg_world_t;

/* Totals over the run, on the device. */
typedef struct {
    unsigned long long steps, episodes, err_eps, cold_eps, fail_eps, died_eps;
    unsigned long long kills;
} fg_tot_t;

enum { FG_SITE_HIST = 1024 };
__device__ unsigned fg_site_key[FG_SITE_HIST];   /* cold site, or fail site | 0x80000000 */
__device__ unsigned fg_site_hits[FG_SITE_HIST];
__device__ fg_tot_t fg_tot;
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
    W->ret += r;
    W->kills += kills;
    W->hits += hits;
    W->dealt += dealt;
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
    W->ret = W->kills = W->hits = W->dealt = 0.0f;
    W->spawns = 0;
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
} *g_fg;

} // namespace

int fg_create(const char *blob, int n, const fg_cfg_t *cfg, char *log_base, size_t log_stride)
{
    g_fg = new fg_state();
    fg_state &S = *g_fg;
    load_blob(blob, S.bl);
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
    upload(S.bl, n, 0, S.d);
    S.R = fg_reset_setup(S.bl, S.d, n, getenv("FP_SCENE_CACHE") ? atoi(getenv("FP_SCENE_CACHE")) : 1);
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
    fg_reset_launch(S.R, S.d, n, S.A.need, (int)S.A.cfg.seed, 1, S.episode, S.bs, st);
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
    } else {
        fprintf(f, "fg_env: shared tree unchanged\n");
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
                   "error rate %.4f (cold %.4f), died %.4f, spawns %.2f\n", a.n, a.score / a.n, a.perf / a.n,
                   a.episode_return / a.n, a.episode_length / a.n, a.err_rate / a.n, a.cold_rate / a.n, a.died / a.n,
                   a.spawns / a.n);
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
