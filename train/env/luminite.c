/* ocean/luminite/luminite.c - Standalone C benchmark, parity dumper, and BC
 * trajectory recorder for ocean/luminite/luminite.h.
 *
 * Build:
 *   ./build.sh luminite --fast
 *
 * Usage:
 *   ./luminite --bench --envs 128 --buffers 2 --steps 300 [--client 0] [--spin-us 0]
 *   ./luminite --parity-dump OUT.bin --envs 16 --steps 100 [--seed 7]
 *   ./luminite --record OUT.lbc --envs 64 --episodes 128 [--max-steps 400]
 */
#include "luminite.h"
#include <dirent.h>
#include <pthread.h>

/* Simulator backend for every pool this driver creates (--sim-backend,
 * --threads, --passthrough). */
static int g_backend = 1;
static int g_threads = 0;
static int g_passthrough = 0;
static int g_eval_mode = 0;
static int g_liquid_radius = 0;
static int g_skip_dust = 0;
static int g_skip_dirty = 0;
static int g_env_mode = 0;
static const char* g_scenarios_file = NULL;
/* --skip-light, --recycle-path, --recycle-min-stage, --recycle-max-eps, --trace-path */
static LumExtraCfg g_xc = {0, "", 2, 256, 8, "", 50, 100, 0, 0, "", 0.0f, 0, 0};

static long proc_kb(const char* path, const char* key) {
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    size_t kl = strlen(key);
    long v = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, kl) == 0 && line[kl] == ':') v = atol(line + kl + 1);
    }
    fclose(f);
    return v;
}

/* PSS and RSS (kB) of this process plus, for a forked tick_env pool, every
 * process in its process group. Returns the process count. */
static int mem_kb(pid_t pgid, long* pss, long* rss) {
    *pss = proc_kb("/proc/self/smaps_rollup", "Pss");
    *rss = proc_kb("/proc/self/status", "VmRSS");
    int n = 1;
    if (pgid <= 0) return n;
    DIR* d = opendir("/proc");
    if (!d) return n;
    struct dirent* de;
    while ((de = readdir(d))) {
        pid_t pid = (pid_t)atoi(de->d_name);
        if (pid <= 0 || getpgid(pid) != pgid) continue;
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/smaps_rollup", (int)pid);
        *pss += proc_kb(path, "Pss");
        snprintf(path, sizeof(path), "/proc/%d/status", (int)pid);
        *rss += proc_kb(path, "VmRSS");
        n++;
    }
    closedir(d);
    return n;
}

typedef struct {
    LumPool* pool;
    Luminite* envs;
    int lo, hi;
    int n_steps;
    int* acts;
    float* obs;
    float* rewards;
    float* terminals;
    uint64_t seed;
} BenchWorkerArg;

static void* bench_worker(void* arg) {
    BenchWorkerArg* a = (BenchWorkerArg*)arg;
    uint64_t rng = a->seed;
    int num_atns = a->pool->num_atns;
    const int* act_sizes = lum_act_sizes(a->pool);
    for (int s = 0; s < a->n_steps; s++) {
        for (int i = a->lo; i < a->hi; i++) {
            for (int h = 0; h < num_atns; h++) {
                a->acts[i * num_atns + h] = (int)(lum_rng_next(&rng) % (uint64_t)act_sizes[h]);
            }
        }
        lum_pool_step_int(a->pool, a->envs, a->lo, a->hi, a->acts, a->obs, a->rewards, a->terminals);
    }
    return NULL;
}

/* Scripted legal-action hunter for BC demonstrations: walk toward the nearest
 * monster, aim one of the 8 directions at it, swing when in reach, jump when
 * blocked or the target is above, with epsilon-random exploration. */
static void heuristic_action(const float* o, uint64_t* rng, int t, int* wander, int* a) {
    float dx = o[376] * 1600.0f, dy = o[377] * 1600.0f;
    int has = o[378] > 0.5f;
    float reach = o[LUM_PLAYER_OFF + 8];
    float vx = o[LUM_PLAYER_OFF + 0];
    if (has) {
        a[0] = fabsf(dx) > 20.0f ? (dx > 0.0f ? 2 : 1) : 0;
        float ang = atan2f(dy, dx);
        a[3] = ((int)lrintf(ang / 0.78539816f) + 8) % 8;
    } else {
        if (lum_rng_next(rng) % 60 == 0) *wander = 3 - *wander;
        a[0] = *wander;
        a[3] = *wander == 2 ? 0 : 4;
    }
    int stuck = a[0] != 0 && fabsf(vx) < 0.02f;
    a[1] = (stuck || (has && dy < -40.0f && (lum_rng_next(rng) & 1)) || lum_rng_next(rng) % 25 == 0) ? 1 : 0;
    a[2] = ((reach > 0.5f || (has && fabsf(dx) < 64.0f && fabsf(dy) < 64.0f)) && (t % 3) != 2) ? 1 : 0;
    a[4] = (lum_rng_next(rng) % 40 == 0) ? (int)(lum_rng_next(rng) % 5) : 0;
    if (lum_rng_next(rng) % 10 == 0) {
        for (int h = 0; h < LUM_NUM_ATNS; h++) a[h] = (int)(lum_rng_next(rng) % (uint64_t)LUM_ACT_SIZES[h]);
    }
}

typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t num_eps;
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t act_sizes[8];
    uint32_t reserved;
    uint64_t total_frames;
} LbcHeader;
typedef char lbc_assert_hdr[sizeof(LbcHeader) == 64 ? 1 : -1];

static int run_record(const char* out_path, int n_envs, int n_eps, int max_steps,
                      int client, uint64_t seed, const char* tick_env, const char* scen) {
    LumPool* p = lum_pool_create(n_envs, 2, 4, max_steps, client, 0, 1, 0, 0, tick_env, scen, seed,
                                 g_backend, g_threads, g_passthrough, g_scenarios_file, g_eval_mode, 0,
                                 g_liquid_radius, g_skip_dust, g_skip_dirty, 0,
                                 0.0f, 0.65f, 256, 2048, NULL);
    if (!p) return 1;
    float* obs = (float*)calloc((size_t)n_envs * LUM_OBS_SIZE, sizeof(float));
    int* acts = (int*)calloc((size_t)n_envs * LUM_NUM_ATNS, sizeof(int));
    lum_pool_reset_all(p, obs);

    size_t cap = (size_t)max_steps + 8;
    float** ep_obs = (float**)calloc((size_t)n_envs, sizeof(float*));
    uint8_t** ep_act = (uint8_t**)calloc((size_t)n_envs, sizeof(uint8_t*));
    int* ep_len = (int*)calloc((size_t)n_envs, sizeof(int));
    int* wander = (int*)calloc((size_t)n_envs, sizeof(int));
    for (int i = 0; i < n_envs; i++) {
        ep_obs[i] = (float*)malloc(cap * LUM_OBS_SIZE * sizeof(float));
        ep_act[i] = (uint8_t*)malloc(cap * LUM_NUM_ATNS);
        wander[i] = 1 + (i & 1);
    }

    char tmp_path[1024];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
    FILE* f = fopen(tmp_path, "wb");
    if (!f) { perror("fopen"); return 1; }
    int64_t* offs = (int64_t*)calloc((size_t)n_eps + 1, sizeof(int64_t));
    /* Body is written as obs blob then act blob; stage acts in memory. */
    size_t act_cap = (size_t)n_eps * cap * LUM_NUM_ATNS;
    uint8_t* all_act = (uint8_t*)malloc(act_cap);
    LbcHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    fwrite(&hdr, sizeof(hdr), 1, f);
    fwrite(offs, sizeof(int64_t), (size_t)n_eps + 1, f);

    uint64_t rng = seed * 7919 + 1;
    int done_eps = 0;
    int64_t frames = 0;
    int t = 0;
    float kills = 0.0f, rets = 0.0f;
    uint64_t t0 = lum_now_ns();
    while (done_eps < n_eps) {
        for (int i = 0; i < n_envs; i++) {
            heuristic_action(obs + (size_t)i * LUM_OBS_SIZE, &rng, t, &wander[i], acts + i * LUM_NUM_ATNS);
            if (p->pending[i] == 0 && ep_len[i] < (int)cap) {
                memcpy(ep_obs[i] + (size_t)ep_len[i] * LUM_OBS_SIZE, obs + (size_t)i * LUM_OBS_SIZE,
                       LUM_OBS_SIZE * sizeof(float));
                for (int h = 0; h < LUM_NUM_ATNS; h++) ep_act[i][ep_len[i] * LUM_NUM_ATNS + h] = (uint8_t)acts[i * LUM_NUM_ATNS + h];
                ep_len[i]++;
            }
        }
        lum_pool_step_int(p, NULL, 0, n_envs, acts, obs, NULL, NULL);
        t++;
        for (int i = 0; i < n_envs && done_eps < n_eps; i++) {
            if (p->last_done[i]) {
                kills += p->ep_kills[i];
                rets += (float)p->ep_ret[i];
                fwrite(ep_obs[i], sizeof(float), (size_t)ep_len[i] * LUM_OBS_SIZE, f);
                memcpy(all_act + (size_t)frames * LUM_NUM_ATNS, ep_act[i], (size_t)ep_len[i] * LUM_NUM_ATNS);
                frames += ep_len[i];
                offs[done_eps + 1] = frames;
                done_eps++;
                ep_len[i] = 0;
            } else if (!p->last_valid[i]) {
                ep_len[i] = 0;
            }
        }
    }
    double wall = (double)(lum_now_ns() - t0) * 1e-9;
    fwrite(all_act, 1, (size_t)frames * LUM_NUM_ATNS, f);
    memcpy(hdr.magic, "LBC1", 4);
    hdr.version = 1;
    hdr.num_eps = (uint32_t)done_eps;
    hdr.obs_dim = LUM_OBS_SIZE;
    hdr.num_atns = LUM_NUM_ATNS;
    for (int h = 0; h < LUM_NUM_ATNS; h++) hdr.act_sizes[h] = (uint32_t)LUM_ACT_SIZES[h];
    hdr.total_frames = (uint64_t)frames;
    fseek(f, 0, SEEK_SET);
    fwrite(&hdr, sizeof(hdr), 1, f);
    fwrite(offs, sizeof(int64_t), (size_t)n_eps + 1, f);
    fclose(f);
    rename(tmp_path, out_path);
    printf("RECORD path=%s eps=%d frames=%lld wall_s=%.2f mean_kills=%.3f mean_ret=%.3f\n",
           out_path, done_eps, (long long)frames, wall, kills / (float)done_eps, rets / (float)done_eps);
    lum_pool_close(p);
    free(p);
    for (int i = 0; i < n_envs; i++) { free(ep_obs[i]); free(ep_act[i]); }
    free(ep_obs); free(ep_act); free(ep_len); free(wander); free(offs); free(all_act);
    free(obs); free(acts);
    return 0;
}

static int cmp_u64(const void* a, const void* b) {
    uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
    return (x > y) - (x < y);
}

static int run_parity_dump(const char* out_path, int n_envs, int n_steps, int buffers, uint64_t seed,
                           int client, int tile_updates, int arena, int max_steps,
                           const char* tick_env, const char* scen) {
    LumPool* p = lum_pool_create(n_envs, buffers, 4, max_steps, client, tile_updates, arena, 0, 1,
                                 tick_env, scen, seed, g_backend, g_threads, g_passthrough,
                                 g_scenarios_file, g_eval_mode, 0,
                                 g_liquid_radius, g_skip_dust, g_skip_dirty, 0,
                                 0.0f, 0.65f, 256, 2048, NULL);
    if (!p) return 1;
    p->r_cell = 0.0f;
    float* obs = (float*)calloc((size_t)n_envs * LUM_OBS_SIZE, sizeof(float));
    float* rew = (float*)calloc((size_t)n_envs, sizeof(float));
    float* term = (float*)calloc((size_t)n_envs, sizeof(float));
    int* acts = (int*)calloc((size_t)n_envs * LUM_NUM_ATNS, sizeof(int));
    lum_pool_reset_all(p, obs);
    FILE* f = fopen(out_path, "wb");
    if (!f) { perror("fopen"); return 1; }
    int32_t hdr[4] = {n_envs, n_steps, LUM_OBS_SIZE, LUM_NUM_ATNS};
    fwrite(hdr, sizeof(int32_t), 4, f);
    fwrite(obs, sizeof(float), (size_t)n_envs * LUM_OBS_SIZE, f);
    /* One action stream per env that advances only on steps the env plays
     * (a pass-through step ignores its action and repeats the last one), so
     * a pass-through run and an immediate-reset run feed every episode the
     * same actions and can be aligned step for step. */
    uint64_t* rng = (uint64_t*)calloc((size_t)n_envs, sizeof(uint64_t));
    for (int i = 0; i < n_envs; i++) rng[i] = seed * 0x9E3779B97F4A7C15ull + (uint64_t)i * 0xD1B54A32D192ED03ull + 1;
    for (int s = 0; s < n_steps; s++) {
        for (int i = 0; i < n_envs; i++) {
            if (p->pending[i]) continue;
            for (int h = 0; h < LUM_NUM_ATNS; h++) {
                acts[i * LUM_NUM_ATNS + h] = (int)(lum_rng_next(&rng[i]) % (uint64_t)LUM_ACT_SIZES[h]);
            }
            acts[i * LUM_NUM_ATNS + 4] = 0; /* lock_slot0 */
        }
        lum_pool_step_int(p, NULL, 0, n_envs, acts, obs, rew, term);
        fwrite(acts, sizeof(int32_t), (size_t)n_envs * LUM_NUM_ATNS, f);
        fwrite(p->te_seeds, sizeof(int32_t), (size_t)n_envs, f);
        fwrite(obs, sizeof(float), (size_t)n_envs * LUM_OBS_SIZE, f);
        fwrite(rew, sizeof(float), (size_t)n_envs, f);
        fwrite(term, sizeof(float), (size_t)n_envs, f);
        fwrite(p->last_valid, 1, (size_t)n_envs, f);
        fwrite(p->last_done, 1, (size_t)n_envs, f);
        fwrite(p->last_term, 1, (size_t)n_envs, f);
    }
    fclose(f);
    printf("PARITY_DUMP path=%s backend=%d passthrough=%d envs=%d steps=%d episodes=%llu\n", out_path,
           p->sim_backend, p->passthrough, n_envs, n_steps, (unsigned long long)p->total_episodes);
    lum_pool_close(p);
    free(p);
    free(obs); free(rew); free(term); free(acts); free(rng);
    return 0;
}

int main(int argc, char** argv) {
    int n_envs = 64, n_steps = 300, buffers = 2, client = 0, spin_us = 0;
    int tile_updates = 0, arena = 1, max_steps = 1000, n_eps = 128;
    uint64_t seed = 7;
    const char* parity_out = NULL;
    const char* record_out = NULL;
    const char* tick_env = LUM_TICK_ENV;
    const char* scen = LUM_SCENARIO;
    int bench = 0;
    for (int i = 1; i < argc; i++) {
        const char* k = argv[i];
        const char* v = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (strcmp(k, "--bench") == 0) { bench = 1; continue; }
        if (!v) break;
        if (strcmp(k, "--envs") == 0) n_envs = atoi(v);
        else if (strcmp(k, "--steps") == 0) n_steps = atoi(v);
        else if (strcmp(k, "--buffers") == 0) buffers = atoi(v);
        else if (strcmp(k, "--client") == 0) client = atoi(v);
        else if (strcmp(k, "--spin-us") == 0) spin_us = atoi(v);
        else if (strcmp(k, "--tile-updates") == 0) tile_updates = atoi(v);
        else if (strcmp(k, "--arena") == 0) arena = atoi(v);
        else if (strcmp(k, "--max-steps") == 0) max_steps = atoi(v);
        else if (strcmp(k, "--episodes") == 0) n_eps = atoi(v);
        else if (strcmp(k, "--seed") == 0) seed = (uint64_t)atoll(v);
        else if (strcmp(k, "--parity-dump") == 0) parity_out = v;
        else if (strcmp(k, "--record") == 0) record_out = v;
        else if (strcmp(k, "--tick-env") == 0) tick_env = v;
        else if (strcmp(k, "--scenario") == 0) scen = v;
        else if (strcmp(k, "--sim-backend") == 0) g_backend = atoi(v);
        else if (strcmp(k, "--threads") == 0) g_threads = atoi(v);
        else if (strcmp(k, "--passthrough") == 0) g_passthrough = atoi(v);
        else if (strcmp(k, "--scenarios-file") == 0) g_scenarios_file = v;
        else if (strcmp(k, "--eval-mode") == 0) g_eval_mode = atoi(v);
        else if (strcmp(k, "--liquid-radius") == 0) g_liquid_radius = atoi(v);
        else if (strcmp(k, "--skip-dust") == 0) g_skip_dust = atoi(v);
        else if (strcmp(k, "--skip-dirty") == 0) g_skip_dirty = atoi(v);
        else if (strcmp(k, "--env-mode") == 0) g_env_mode = atoi(v);
        else if (strcmp(k, "--skip-light") == 0) g_xc.skip_light = atoi(v);
        else if (strcmp(k, "--recycle-path") == 0) g_xc.recycle_path = v;
        else if (strcmp(k, "--recycle-min-stage") == 0) g_xc.recycle_min_stage = atoi(v);
        else if (strcmp(k, "--recycle-max-eps") == 0) g_xc.recycle_max_eps = atoi(v);
        else if (strcmp(k, "--recycle-flush-every") == 0) g_xc.recycle_flush_every = atoi(v);
        else if (strcmp(k, "--trace-path") == 0) g_xc.trace_path = v;
        else if (strcmp(k, "--boss-type") == 0) g_xc.boss_type = atoi(v);
        else if (strcmp(k, "--boss-hp-pct") == 0) g_xc.boss_hp_pct = atoi(v);
        else if (strcmp(k, "--stall-steps") == 0) g_xc.stall_steps = atoi(v);
        else { fprintf(stderr, "unknown argument %s\n", k); return 2; }
        i++;
    }
    if (parity_out) {
        if (buffers < 1) buffers = 1;
        if (buffers > LUM_MAX_GROUPS) buffers = LUM_MAX_GROUPS;
        if (buffers > n_envs) buffers = n_envs;
        return run_parity_dump(parity_out, n_envs, n_steps, buffers, seed, client, tile_updates, arena,
                               max_steps, tick_env, scen);
    }
    if (record_out) {
        return run_record(record_out, n_envs, n_eps, max_steps, client, seed, tick_env, scen);
    }
    if (!bench) {
        fprintf(stderr, "usage: luminite --bench | --parity-dump OUT | --record OUT.lbc [options]\n");
        return 2;
    }
    if (buffers < 1) buffers = 1;
    if (buffers > LUM_MAX_GROUPS) buffers = LUM_MAX_GROUPS;
    if (buffers > n_envs) buffers = n_envs;

    uint64_t t_boot0 = lum_now_ns();
    int critic_obs = (g_env_mode == 1 || g_env_mode == 2) ? LUM_PROG_CRITIC_OBS_SIZE : 0;
    LumPool* p = lum_pool_create(n_envs, buffers, 4, max_steps, client, tile_updates, arena,
                                 spin_us, 0, tick_env, scen, seed, g_backend, g_threads, g_passthrough,
                                 g_scenarios_file, g_eval_mode, critic_obs,
                                 g_liquid_radius, g_skip_dust, g_skip_dirty, g_env_mode,
                                 0.0f, 0.65f, 256, 2048, &g_xc);
    if (!p) return 1;
    int obs_size = p->actor_obs_size + p->critic_obs_size;
    Luminite* envs = (Luminite*)calloc((size_t)n_envs, sizeof(Luminite));
    float* obs = (float*)calloc((size_t)n_envs * (size_t)obs_size, sizeof(float));
    int* acts = (int*)calloc((size_t)n_envs * (size_t)p->num_atns, sizeof(int));
    float* rewards = (float*)calloc((size_t)n_envs, sizeof(float));
    float* terminals = (float*)calloc((size_t)n_envs, sizeof(float));
    lum_pool_reset_all(p, obs);
    double boot_s = (double)(lum_now_ns() - t_boot0) * 1e-9;

    /* Warmup 20 steps (all groups) */
    BenchWorkerArg w = {p, envs, 0, n_envs, 20, acts, obs, rewards, terminals, 99};
    bench_worker(&w);
    p->t_kick_ns = p->t_wait_ns = p->t_rew_ns = p->t_feat_ns = p->t_batch_ns = 0;
    p->total_steps = p->n_batches = p->total_episodes = 0;
    p->wait_samples_cap = (uint64_t)buffers * (uint64_t)n_steps;
    p->wait_samples = (uint64_t*)calloc((size_t)p->wait_samples_cap, sizeof(uint64_t));
    p->wait_samples_idx = 0;

    uint64_t t0 = lum_now_ns();
    if (buffers == 1) {
        BenchWorkerArg a = {p, envs, 0, n_envs, n_steps, acts, obs, rewards, terminals, 12345};
        bench_worker(&a);
    } else {
        BenchWorkerArg args[LUM_MAX_GROUPS];
        pthread_t th[LUM_MAX_GROUPS];
        for (int b = 0; b < buffers; b++) {
            args[b] = (BenchWorkerArg){
                p, envs, p->group_start[b], p->group_start[b + 1], n_steps,
                acts, obs, rewards, terminals, 12345ull + (uint64_t)b * 67890ull
            };
            pthread_create(&th[b], NULL, bench_worker, &args[b]);
        }
        for (int b = 0; b < buffers; b++) {
            pthread_join(th[b], NULL);
        }
    }
    double wall_s = (double)(lum_now_ns() - t0) * 1e-9;
    double wait_p50_us = 0.0, wait_p95_us = 0.0, wait_p99_us = 0.0;
    uint64_t ws_n = p->wait_samples_idx < p->wait_samples_cap ? p->wait_samples_idx : p->wait_samples_cap;
    if (ws_n > 0) {
        qsort(p->wait_samples, (size_t)ws_n, sizeof(uint64_t), cmp_u64);
        wait_p50_us = (double)p->wait_samples[(ws_n - 1) * 50 / 100] * 1e-3;
        wait_p95_us = (double)p->wait_samples[(ws_n - 1) * 95 / 100] * 1e-3;
        wait_p99_us = (double)p->wait_samples[(ws_n - 1) * 99 / 100] * 1e-3;
    }
    double sps = (double)p->total_steps / wall_s;
    double inv_b = p->n_batches ? (1e-3 / (double)p->n_batches) : 0.0;
    long pss_kb = 0, rss_kb = 0;
    int nproc = mem_kb(p->sim_backend ? -1 : p->pid, &pss_kb, &rss_kb);
    /* Backend 1 reset receipts: resets, swaps of a staged spare, in-place
     * resets on the step path, and step-path reset time. */
    tr_mt_stats_t ms;
    memset(&ms, 0, sizeof(ms));
    if (p->mt) tr_mt_get_stats(p->mt, &ms);
    printf("RESULT backend=%d passthrough=%d envs=%d buffers=%d client=%d threads=%d spin_us=%d boot_s=%.2f "
           "wall_s=%.3f steps=%llu eps=%llu "
           "sps=%.1f fps=%.1f hung=%llu batch_us=%.1f kick_us=%.1f wait_us=%.1f "
           "wait_p50_us=%.1f wait_p95_us=%.1f wait_p99_us=%.1f sim_us=%.1f rew_us=%.1f "
           "feat_us=%.1f pss_mb=%.0f rss_mb=%.0f procs=%d resets=%llu swap_resets=%llu sync_resets=%llu "
           "reset_mean_us=%.1f reset_max_us=%.1f stage_mean_ms=%.2f job_us=%.1f env_us=%.1f "
           "env_max_us=%.1f thread_util=%.3f\n",
           p->sim_backend, p->passthrough, n_envs, buffers, client, ms.threads_per_group, spin_us, boot_s,
           wall_s, (unsigned long long)p->total_steps, (unsigned long long)p->total_episodes,
           sps, sps * 4.0, (unsigned long long)p->hung,
           (double)p->t_batch_ns * inv_b, (double)p->t_kick_ns * inv_b,
           (double)p->t_wait_ns * inv_b, wait_p50_us, wait_p95_us, wait_p99_us,
           (double)p->t_wait_ns * inv_b, (double)p->t_rew_ns * inv_b,
           (double)p->t_feat_ns * inv_b, (double)pss_kb / 1024.0, (double)rss_kb / 1024.0, nproc,
           (unsigned long long)ms.resets, (unsigned long long)ms.swap_resets,
           (unsigned long long)ms.sync_resets,
           ms.resets ? (double)ms.reset_ns / (double)ms.resets * 1e-3 : 0.0, (double)ms.reset_max_ns * 1e-3,
           ms.swap_resets ? (double)ms.stage_ns / (double)ms.swap_resets * 1e-6 : 0.0,
           /* job: group step wall; env: one env step; env_max: the job's slowest env;
            * thread_util: env time / (job wall x threads per group). */
           ms.jobs ? (double)ms.job_ns / (double)ms.jobs * 1e-3 : 0.0,
           ms.steps ? (double)ms.env_ns / (double)ms.steps * 1e-3 : 0.0,
           ms.jobs ? (double)ms.env_max_ns / (double)ms.jobs * 1e-3 : 0.0,
           (ms.job_ns && ms.threads_per_group)
               ? (double)ms.env_ns / ((double)ms.job_ns * (double)ms.threads_per_group) : 0.0);
    if (p->rec_mode) {
        printf("RECORDER mode=%d accepted=%llu ring=%d inserts=%llu flushes=%llu\n", p->rec_mode,
               (unsigned long long)p->rec_accepted, p->rec_count, (unsigned long long)p->rec_seq,
               (unsigned long long)p->rec_flushes);
        fflush(stdout);
    }
    lum_pool_close(p);
    free(p);
    free(envs); free(obs); free(acts); free(rewards); free(terminals);
    return 0;
}
