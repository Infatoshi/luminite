/* hellstone.cu: PufferLib 5 GPU env over the full hellstone GPU tick.
 *
 * A thin wrapper: the world batch, step, reset, observation and reward are
 * stardust/world/fg_env.cu (compiled as its own -rdc unit with the
 * gen_full.py units; build_full_trainer.sh links them). This file is the
 * ENV_HEADER pufferl.cu includes: the Log and Env types the trainer reads
 * and the puf_* hooks. Observation, actions and reward are the slim arena
 * env's (stardust/puffer/terraria, tick_env.c): 379 floats, multidiscrete
 * {3, 2, 2, 9}, kills / damage / hits / approach weights.
 *
 * [env] keys: blob (full_cpu export, headless + shared tree), max_steps,
 * frame_skip, seed, random_actions (1: uniform random actions, a baseline),
 * r_kill, r_dealt, r_hit, r_approach, r_err, r_taken; the state archive
 * (fg_env.h): r_cell, arch_slots, arch_p, cell_tiles, arch_any; fidelity:
 * liquid_off; starts (other saves of the same world, comma separated).
 */
#ifndef PUFFER_HELLSTONE_CU
#define PUFFER_HELLSTONE_CU

#define PUF_BACKEND PUF_GPU

#include <cuda_runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(from_float) && !defined(PRECISION_FLOAT)
typedef precision_t obs_t;
#else
typedef float obs_t;
#endif
#include "pufferenv.h"
#include "fg_env.h"

#define OBS_SIZE FG_OBS
#define NUM_ATNS FG_ATNS
#define ACT_SIZES {3, 2, 2, 9}

/* fg_log_t's fields, in order (fg_env.h). */
struct Log {
    float score;
    float perf;
    float episode_return;
    float episode_length;
    float hits;
    float dealt;
    float err_rate;
    float cold_rate;
    float died;
    float spawns;
    float new_cells;
    float from_arch;
    float n;
};
static_assert(sizeof(Log) == sizeof(fg_log_t), "Log must match fg_log_t");

struct Env {
    Log log; /* first: fg_env writes it at the Env stride */
    Agent agents[1];
    int num_agents;
    int tag;
    int boundary_reached;
    unsigned int rng;
};

static struct {
    Env* envs;
    int n;
    obs_t* observations;
    float* obs_f; /* fg_env's float observations */
    float* actions;
    float* rewards;
    float* terminals;
    cudaStream_t stream;
} g_hs;

static void hs_check(const char* where)
{
    cudaError_t e = cudaGetLastError();
    if (e != cudaSuccess) {
        size_t fr = 0, tot = 0;
        cudaMemGetInfo(&fr, &tot);
        fprintf(stderr, "hellstone: CUDA error in %s: %s (%zu MB free of %zu MB)\n", where, cudaGetErrorString(e),
                fr >> 20, tot >> 20);
        exit(3);
    }
}

static float hs_kw(Dict* kwargs, const char* key, float dflt)
{
    DictItem* it = dict_find(kwargs, key);
    return it ? (float)it->value : dflt;
}

__global__ void hs_k_obs(const float* src, obs_t* dst, size_t n)
{
    size_t i = (size_t)blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n)
        dst[i] = (obs_t)src[i];
}

__global__ void hs_k_init_envs(Env* envs, int n)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) {
        memset(&envs[i], 0, sizeof(Env));
        envs[i].num_agents = 1;
    }
}

Env* puf_vec_create(int n, Dict* env_kwargs, obs_t* observations, float* actions, float* rewards,
                    float* terminals)
{
    DictItem* blob = dict_find(env_kwargs, "blob");
    fg_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.max_steps = (int32_t)hs_kw(env_kwargs, "max_steps", 250);
    cfg.frame_skip = (int32_t)hs_kw(env_kwargs, "frame_skip", 4);
    cfg.seed = (uint32_t)hs_kw(env_kwargs, "seed", 1);
    cfg.random_actions = (int32_t)hs_kw(env_kwargs, "random_actions", 0);
    cfg.r_kill = hs_kw(env_kwargs, "r_kill", 1.0f);
    cfg.r_dealt = hs_kw(env_kwargs, "r_dealt", 0.1f);
    cfg.r_hit = hs_kw(env_kwargs, "r_hit", 0.3f);
    cfg.r_approach = hs_kw(env_kwargs, "r_approach", 0.1f);
    cfg.r_err = hs_kw(env_kwargs, "r_err", 1.0f);
    cfg.r_taken = hs_kw(env_kwargs, "r_taken", 0.0f);
    cfg.r_cell = hs_kw(env_kwargs, "r_cell", 0.0f);
    cfg.arch_slots = (int32_t)hs_kw(env_kwargs, "arch_slots", 0);
    cfg.arch_p = hs_kw(env_kwargs, "arch_p", 0.5f);
    cfg.cell_tiles = (int32_t)hs_kw(env_kwargs, "cell_tiles", 8);
    cfg.arch_any = (int32_t)hs_kw(env_kwargs, "arch_any", 0);
    cfg.liquid_off = (int32_t)hs_kw(env_kwargs, "liquid_off", 0);
    DictItem* starts = dict_find(env_kwargs, "starts");
    cfg.starts = starts && starts->str && strcmp(starts->str, "none") ? starts->str : nullptr;
    if (!blob || !blob->str || !blob->str[0]) {
        fprintf(stderr, "hellstone: [env] blob is required\n");
        exit(1);
    }
    cudaMalloc((void**)&g_hs.envs, sizeof(Env) * (size_t)n);
    hs_k_init_envs<<<(n + 255) / 256, 256>>>(g_hs.envs, n);
    cudaMalloc((void**)&g_hs.obs_f, sizeof(float) * FG_OBS * (size_t)n);
    hs_check("env allocation");
    g_hs.n = n;
    g_hs.observations = observations;
    g_hs.actions = actions;
    g_hs.rewards = rewards;
    g_hs.terminals = terminals;
    g_hs.stream = 0;
    fg_create(blob->str, n, &cfg, (char*)g_hs.envs, sizeof(Env));
    hs_check("fg_create");
    fprintf(stderr, "hellstone: %d worlds, blob %s, max_steps %d, frame_skip %d, random_actions %d\n", n, blob->str,
            cfg.max_steps, cfg.frame_skip, cfg.random_actions);
    return g_hs.envs;
}

void puf_bind_stream(cudaStream_t stream) { g_hs.stream = stream; }

void puf_init(Env* env, Dict*) { env->num_agents = 1; }

static void hs_obs_out(void)
{
    size_t cnt = (size_t)g_hs.n * FG_OBS;
    hs_k_obs<<<(unsigned)((cnt + 255) / 256), 256, 0, g_hs.stream>>>(g_hs.obs_f, g_hs.observations, cnt);
}

void puf_reset(Env*)
{
    fg_reset(g_hs.stream, g_hs.obs_f, g_hs.rewards, g_hs.terminals);
    hs_obs_out();
    hs_check("reset");
}

void puf_step(Env*)
{
    fg_step(g_hs.stream, g_hs.actions, g_hs.obs_f, g_hs.rewards, g_hs.terminals);
    hs_obs_out();
    hs_check("step");
}

void puf_close(Env*)
{
    fg_close();
}

void puf_render(Env*) {}

void puf_log(Log* log, Dict* out)
{
    dict_set(out, "score", log->score);
    dict_set(out, "perf", log->perf);
    dict_set(out, "episode_return", log->episode_return);
    dict_set(out, "episode_length", log->episode_length);
    dict_set(out, "hits", log->hits);
    dict_set(out, "dealt", log->dealt);
    dict_set(out, "err_rate", log->err_rate);
    dict_set(out, "cold_rate", log->cold_rate);
    dict_set(out, "died", log->died);
    dict_set(out, "spawns", log->spawns);
    dict_set(out, "new_cells", log->new_cells);
    dict_set(out, "from_arch", log->from_arch);
}

#endif
