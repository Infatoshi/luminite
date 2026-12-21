/* csrc/nn/env/binding.c - Static VecEnv binding for Luminite. */
#include "luminite.h"

static int g_lum_obs_size = LUM_OBS_SIZE;
static int g_lum_num_atns = LUM_NUM_ATNS;
static int g_lum_act_sizes[LUM_MAX_ATNS] = {3, 2, 2, 8, 5, 0};
static int g_lum_puffer_obs = 0;
#define OBS_SIZE g_lum_obs_size
#define NUM_ATNS g_lum_num_atns
#define MY_ACT_SIZES_DYNAMIC
#define OBS_TENSOR_T FloatTensor

#define MY_VEC_INIT
#define MY_VEC_CLOSE
#define MY_VEC_RESET luminite_vec_reset
#define MY_VEC_STEP luminite_vec_step
#define MY_VEC_STEP_RANGE luminite_vec_step_range
/* Runtime env knob hook (set_env_param). */
#define MY_SET_PARAM luminite_set_param

#define Env Luminite
#include "vecenv.h"

int* get_act_sizes(void) { return g_lum_act_sizes; }
int get_num_act_sizes(void) { return g_lum_num_atns; }

int luminite_set_param(const char* key, double value) { return lum_set_param_all(key, value); }

static double luminite_kw(Dict* kwargs, const char* key, double defval) {
    if (!kwargs) return defval;
    DictItem* it = dict_get_unsafe(kwargs, key);
    return it ? it->value : defval;
}

static const char* luminite_kw_str(Dict* kwargs, const char* key, const char* defval) {
    if (!kwargs) return defval;
    DictItem* it = dict_get_unsafe(kwargs, key);
    return (it && it->ptr) ? (const char*)it->ptr : defval;
}

void luminite_vec_reset(StaticVec* vec) {
    if (!vec || vec->size <= 0) return;
    LumPool* pool = vec->envs[0].pool;
    lum_pool_reset_all(pool, vec->observations.data);
}

void luminite_vec_step(StaticVec* vec) {
    if (!vec || vec->size <= 0) return;
    LumPool* pool = vec->envs[0].pool;
    lum_pool_step_range(pool, vec->envs, 0, vec->size,
                        vec->actions, vec->observations.data,
                        vec->rewards, vec->terminals);
}

void luminite_vec_step_range(StaticVec* vec, int env_start, int env_count, int num_workers) {
    (void)num_workers;
    if (!vec || env_count <= 0) return;
    LumPool* pool = vec->envs[0].pool;
    lum_pool_step_range(pool, vec->envs, env_start, env_start + env_count,
                        vec->actions, vec->observations.data,
                        vec->rewards, vec->terminals);
}

Env* my_vec_init(int* num_envs_out, int* buffer_env_starts, int* buffer_env_counts,
                 Dict* vec_kwargs, Dict* env_kwargs) {
    int total_agents = (int)dict_get(vec_kwargs, "total_agents")->value;
    int num_buffers = (int)dict_get(vec_kwargs, "num_buffers")->value;
    if (total_agents % num_buffers != 0) {
        fprintf(stderr, "[luminite] FATAL: total_agents %d not divisible by num_buffers %d\n",
                total_agents, num_buffers);
        exit(1);
    }
    int agents_per_buffer = total_agents / num_buffers;

    int frame_skip   = (int)luminite_kw(env_kwargs, "frame_skip", 4);
    int max_steps    = (int)luminite_kw(env_kwargs, "max_steps", 1000);
    int client_mode  = (int)luminite_kw(env_kwargs, "client_mode", 0);
    int tile_updates = (int)luminite_kw(env_kwargs, "tile_updates", 0);
    int arena        = (int)luminite_kw(env_kwargs, "arena", 1);
    int spin_us      = (int)luminite_kw(env_kwargs, "spin_us", 0);
    int lock_slot0   = (int)luminite_kw(env_kwargs, "lock_slot0", 0);
    uint64_t seed    = (uint64_t)luminite_kw(env_kwargs, "seed", 42);
    const char* tick_env = luminite_kw_str(env_kwargs, "tick_env", "");
    const char* scenario = luminite_kw_str(env_kwargs, "scenario", "");
    /* 1 = in-process libluminite_env.so (default), 0 = forked tick_env */
    int sim_backend  = (int)luminite_kw(env_kwargs, "sim_backend", 1);
    /* backend 1 threads per group incl. the buffer thread, 0 = min(agents_per_buffer, 64) */
    int n_threads    = (int)luminite_kw(env_kwargs, "n_threads", 0);
    /* backend 1: 0 = immediate auto-reset (default), 1 = tick_env pass-through step */
    int passthrough  = (int)luminite_kw(env_kwargs, "passthrough_reset", 0);
    const char* scenarios_file = luminite_kw_str(env_kwargs, "scenarios_file", "");
    int eval_mode    = (int)luminite_kw(env_kwargs, "eval_mode", 0);
    int liquid_radius = (int)luminite_kw(env_kwargs, "liquid_radius", 0);
    int skip_dust     = (int)luminite_kw(env_kwargs, "skip_dust", 0);
    int skip_dirty    = (int)luminite_kw(env_kwargs, "skip_dirty", 0);
    int env_mode      = (int)luminite_kw(env_kwargs, "env_mode", 0);
    int default_critic = (env_mode == 1 || env_mode == 2) ? LUM_PROG_CRITIC_OBS_SIZE : 0;
    int critic_obs_size = (int)luminite_kw(env_kwargs, "critic_obs_size", default_critic);
    if (critic_obs_size < 0) critic_obs_size = 0;
    float goexplore_p       = (float)luminite_kw(env_kwargs, "goexplore_p", 0.0);
    float goexplore_decay   = (float)luminite_kw(env_kwargs, "goexplore_decay", 0.65);
    int goexplore_max_cells = (int)luminite_kw(env_kwargs, "goexplore_max_cells", 256);
    int goexplore_max_ram_mb = (int)luminite_kw(env_kwargs, "goexplore_max_ram_mb", 2048);
    LumExtraCfg xc;
    xc.skip_light          = (int)luminite_kw(env_kwargs, "skip_light", 0);
    xc.recycle_path        = luminite_kw_str(env_kwargs, "recycle_path", "");
    xc.recycle_min_stage   = (int)luminite_kw(env_kwargs, "recycle_min_stage", 2);
    xc.recycle_max_eps     = (int)luminite_kw(env_kwargs, "recycle_max_eps", 256);
    xc.recycle_flush_every = (int)luminite_kw(env_kwargs, "recycle_flush_every", 8);
    xc.trace_path          = luminite_kw_str(env_kwargs, "trace_path", "");
    xc.boss_type           = (int)luminite_kw(env_kwargs, "boss_type", 50);
    xc.boss_hp_pct         = (int)luminite_kw(env_kwargs, "boss_hp_pct", 100);
    xc.zero_obs            = (int)luminite_kw(env_kwargs, "zero_obs", 0);
    xc.stall_steps         = (int)luminite_kw(env_kwargs, "stall_steps", 0);
    /* Online DAgger collector (training only; eval_mode=1 + dagger_path is refused) */
    xc.dagger_path         = luminite_kw_str(env_kwargs, "dagger_path", "");
    xc.dagger_beta         = (float)luminite_kw(env_kwargs, "dagger_beta", 0.0);
    xc.dagger_max_eps      = (int)luminite_kw(env_kwargs, "dagger_max_eps", 256);
    xc.dagger_wood_target  = (int)luminite_kw(env_kwargs, "dagger_wood_target", 48);
    if (env_mode == 2 && eval_mode == 1 && xc.boss_hp_pct != 100) {
        fprintf(stderr, "[luminite] FATAL: eval_mode=1 requires boss_hp_pct=100 (got %d)\n",
                xc.boss_hp_pct);
        exit(1);
    }
    if (env_mode == 2) {
        g_lum_obs_size = LUM_BOSS_OBS_SIZE + critic_obs_size;
        g_lum_num_atns = LUM_BOSS_NUM_ATNS;
        for (int h = 0; h < LUM_BOSS_NUM_ATNS; h++) g_lum_act_sizes[h] = LUM_BOSS_ACT_SIZES[h];
    } else if (env_mode == 1) {
        g_lum_obs_size = LUM_PROG_OBS_SIZE + critic_obs_size;
        g_lum_num_atns = LUM_PROG_NUM_ATNS;
        for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) g_lum_act_sizes[h] = LUM_PROG_ACT_SIZES[h];
    } else {
        g_lum_obs_size = LUM_OBS_SIZE + critic_obs_size;
        g_lum_num_atns = LUM_NUM_ATNS;
        for (int h = 0; h < LUM_NUM_ATNS; h++) g_lum_act_sizes[h] = LUM_ACT_SIZES[h];
    }

    /* One env group per rollout buffer (double-buffering = 2 groups). */
    LumPool* pool = lum_pool_create(total_agents, num_buffers, frame_skip, max_steps,
                                     client_mode, tile_updates, arena, spin_us, lock_slot0,
                                     tick_env, scenario, seed, sim_backend, n_threads, passthrough,
                                     scenarios_file, eval_mode, critic_obs_size,
                                     liquid_radius, skip_dust, skip_dirty, env_mode,
                                     goexplore_p, goexplore_decay,
                                     goexplore_max_cells, goexplore_max_ram_mb, &xc);
    if (!pool) {
        fprintf(stderr, "[luminite] FATAL: lum_pool_create failed\n");
        exit(1);
    }
    int puffer_obs   = (int)luminite_kw(env_kwargs, "puffer_obs", 0);
    g_lum_puffer_obs = puffer_obs ? 1 : 0;
    pool->puffer_obs = g_lum_puffer_obs;
    pool->r_dealt    = (float)luminite_kw(env_kwargs, "r_dealt", 0.1);
    pool->r_kill     = (float)luminite_kw(env_kwargs, "r_kill", 1.0);
    pool->r_taken    = (float)luminite_kw(env_kwargs, "r_taken", 0.05);
    pool->r_dead     = (float)luminite_kw(env_kwargs, "r_dead", 2.0);
    pool->r_approach = (float)luminite_kw(env_kwargs, "r_approach", 0.1);
    pool->r_err      = (float)luminite_kw(env_kwargs, "r_err", 1.0);
    pool->r_hit      = (float)luminite_kw(env_kwargs, "r_hit", 0.3);
    pool->r_gel      = (float)luminite_kw(env_kwargs, "r_gel", 0.0);
    pool->r_coins    = (float)luminite_kw(env_kwargs, "r_coins", 0.0);
    pool->r_cell     = (float)luminite_kw(env_kwargs, "r_cell", 0.0);
    pool->cell_tiles = (int)luminite_kw(env_kwargs, "cell_tiles", 8);

    Env* envs = (Env*)calloc((size_t)total_agents, sizeof(Env));
    for (int i = 0; i < total_agents; i++) {
        envs[i].num_agents = 1;
        envs[i].slot_id = i;
        envs[i].pool = pool;
    }
    for (int b = 0; b < num_buffers; b++) {
        buffer_env_starts[b] = b * agents_per_buffer;
        buffer_env_counts[b] = agents_per_buffer;
    }
    *num_envs_out = total_agents;
    return envs;
}

void my_vec_close(Env* envs) {
    if (!envs) return;
    LumPool* pool = envs[0].pool;
    if (pool) {
        lum_pool_close(pool);
        free(pool);
        envs[0].pool = NULL;
    }
}

void my_init(Env* env, Dict* kwargs) {
    (void)env;
    (void)kwargs;
}

void my_log(Log* log, Dict* out) {
    dict_set(out, "perf", log->perf);
    dict_set(out, "score", log->score);
    dict_set(out, "episode_return", log->episode_return);
    dict_set(out, "episode_length", log->episode_length);
    dict_set(out, "kills", log->kills);
    dict_set(out, "dealt", log->dealt);
    dict_set(out, "hits", log->hits);
    dict_set(out, "taken", log->taken);
    dict_set(out, "death_rate", log->death_rate);
    dict_set(out, "err_rate", log->err_rate);
    dict_set(out, "cells", log->cells);
    dict_set(out, "ep_nov", log->ep_nov);
    dict_set(out, "milestones", log->milestones);
    dict_set(out, "max_milestones", log->max_milestones);
    dict_set(out, "wood", log->wood);
    dict_set(out, "stone", log->stone);
    dict_set(out, "ore", log->ore);
    dict_set(out, "bars", log->bars);
    dict_set(out, "m_wood1", log->m_wood1);
    dict_set(out, "m_wood10", log->m_wood10);
    dict_set(out, "m_craft_wb", log->m_craft_wb);
    dict_set(out, "m_place_wb", log->m_place_wb);
    dict_set(out, "m_stone20", log->m_stone20);
    dict_set(out, "m_ore", log->m_ore);
    dict_set(out, "m_torch", log->m_torch);
    dict_set(out, "m_furnace", log->m_furnace);
    dict_set(out, "m_sword", log->m_sword);
    dict_set(out, "m_kill", log->m_kill);
    dict_set(out, "m_bar", log->m_bar);
    dict_set(out, "m_anvil", log->m_anvil);
    dict_set(out, "m_pick", log->m_pick);
    dict_set(out, "m_place_furn", log->m_place_furn);
    dict_set(out, "m_bow", log->m_bow);
    dict_set(out, "m_armor", log->m_armor);
    dict_set(out, "ge_cells", log->ge_cells);
    dict_set(out, "ge_max_tier", log->ge_max_tier);
    dict_set(out, "ge_ram_mb", log->ge_ram_mb);
    dict_set(out, "ge_samples", log->ge_samples);
    dict_set(out, "recycle_eps", log->recycle_eps);
    dict_set(out, "recycle_ring", log->recycle_ring);
    /* Fresh t=0 episodes only: every field is divided by the total episode
     * count n, so the ratio is the mean over t=0 episodes. */
    dict_set(out, "t0_milestones", log->t0_n > 0.0f ? log->t0_milestones / log->t0_n : 0.0f);
    dict_set(out, "t0_frac", log->t0_n);
    dict_set(out, "boss_kill", log->boss_kill);
    dict_set(out, "boss_hp_frac", log->boss_hp_frac);
    dict_set(out, "boss_dmg", log->boss_dmg);
    dict_set(out, "grapple_uses", log->grapple_uses);
    dict_set(out, "heal_uses", log->heal_uses);
}
