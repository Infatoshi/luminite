/*
 * luminite_profile: built-in subsystem tick profiler for hellstone.
 *
 * Measures exact CLOCK_MONOTONIC nanosecond breakdowns per Terraria tick
 * phase across 1, 8, and 32 threads (or any --threads list) in both
 * client-faithful (--client 1) and dedicated/headless (--client 0) modes.
 *
 * Usage:
 *   luminite_profile --scenario PATH [--ticks 500] [--client 0|1]
 *                    [--threads 1,8,32] [--frame-skip 4] [--warmup 0]
 *                    [--json-out PATH] [--json-only]
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "terraria/client_frame.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_profile.h"
#include "terraria/tick_sim.h"
#include "terraria/world/ambient_wind.h"

#define PROF_ARENA_BYTES ((size_t)2 * 1024 * 1024 * 1024)
#define PROF_MAX_THREADS 64
#define PROF_MAX_SWEEP 16

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int target;
    int count;
    int phase;
} prof_barrier_t;

static void prof_barrier_init(prof_barrier_t *b, int target)
{
    pthread_mutex_init(&b->mu, NULL);
    pthread_cond_init(&b->cv, NULL);
    b->target = target;
    b->count = 0;
    b->phase = 0;
}

static void prof_barrier_destroy(prof_barrier_t *b)
{
    pthread_mutex_destroy(&b->mu);
    pthread_cond_destroy(&b->cv);
}

static void prof_barrier_wait(prof_barrier_t *b)
{
    int my_phase;
    pthread_mutex_lock(&b->mu);
    my_phase = b->phase;
    b->count++;
    if (b->count >= b->target) {
        b->count = 0;
        b->phase++;
        pthread_cond_broadcast(&b->cv);
    } else {
        while (b->phase == my_phase)
            pthread_cond_wait(&b->cv, &b->mu);
    }
    pthread_mutex_unlock(&b->mu);
}

typedef struct {
    const char *scenario;
    int ticks;
    int warmup;
    int client;
    int thread_idx;
    pthread_mutex_t *load_mu;
    prof_barrier_t *start_bar;
    prof_barrier_t *end_bar;
    tr_tick_profile_t prof;
    double wall_s;
    double load_s;
    int failed;
    char err[1024];
} worker_arg_t;

typedef struct {
    int threads;
    int ticks_per_thread;
    uint64_t total_ticks;
    double wall_s;
    double ticks_per_s;
    double steps_per_s;
    tr_tick_profile_t agg;
} run_result_t;

static double mono_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int setup_world(const char *scenario, int client, void **mem_out,
                       tr_ck_arena_t *arena, tr_tick_checkpoint_t *ck,
                       tr_tick_sim_t **sim_out, char *err, size_t err_cap)
{
    void *mem = NULL;
    tr_tick_sim_t *sim = NULL;
    int rc;
    int32_t i;

    mem = malloc(PROF_ARENA_BYTES);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim) {
        snprintf(err, err_cap, "out of memory allocating arena/sim");
        free(mem);
        free(sim);
        return -1;
    }
    tr_ck_arena_init(arena, mem, PROF_ARENA_BYTES);
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    rc = tr_tick_checkpoint_load(scenario, arena, ck, err, err_cap);
    if (rc != TR_CK_OK) {
        free(sim);
        free(mem);
        return -1;
    }
    if (tr_tick_sim_load(sim, ck) != TR_TICK_OK) {
        snprintf(err, err_cap, "sim load failed: %.400s", sim->err);
        tr_tick_sim_free_pools(sim);
        free(sim);
        free(mem);
        return -1;
    }
    tr_tick_sim_repair_projectile_damage_types(sim);
    memset(&sim->bestiary, 0, sizeof(sim->bestiary));
    tr_ambient_wind_start(sim);
    sim->scene_scan_cache = 1;
    sim->waterfall_lights = 1;
    sim->client_skies = 1;
    sim->main_rand.verify = 0;
    sim->gen_rand.verify = 0;
    sim->main_rand.calls = NULL;
    sim->gen_rand.calls = NULL;
    sim->world.ded_serv = client ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    sim->world.wave_quality = 0;
    sim->world.use_heat_distortion = 0;
    sim->world.use_storm_effects = 0;
    sim->server_cosmetics = client ? 0 : 1;
    sim->player_update_full = 1;
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++)
        sim->players[i].release_use_item = 1;
    sim->world.ignore_errors = 0;
    sim->world.show_item_text = 0;
    sim->rl_liquid_radius = 0;
    sim->rl_skip_dust = 0;
    sim->rl_skip_dirty = 0;
    if (client) {
        rc = tr_client_frame_start(sim);
        if (rc != TR_TICK_OK) {
            snprintf(err, err_cap, "client_frame_start failed: %.400s", sim->err);
            tr_tick_sim_free_pools(sim);
            free(sim);
            free(mem);
            return -1;
        }
    }
    *mem_out = mem;
    *sim_out = sim;
    return 0;
}

static int step_one_tick(tr_tick_sim_t *sim, int client, int32_t tick_num)
{
    tr_tick_action_t act;
    int rc;

    tr_tick_action_idle(&act);
    if (sim->world.my_player >= 0 && sim->world.my_player < sim->player_count)
        act.selected_item = sim->players[sim->world.my_player].selected_item;
    if (client) {
        rc = tr_client_frame_before_tick(sim, tick_num);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_tick_apply_action(sim, &act);
    if (rc != TR_TICK_OK)
        return rc;
    if (client)
        tr_client_frame_after_action(sim, 0, 0);
    rc = tr_tick_run_in_world(sim);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.my_player >= 0 && sim->world.my_player < sim->player_count)
        sim->players[sim->world.my_player].is_controlled_by_film = 0;
    sim->world.ded_serv = client ? 0 : 1;
    sim->world.net_mode = 0;
    sim->world.game_menu = 0;
    sim->world.my_player = 0;
    return TR_TICK_OK;
}

static void *worker_main(void *arg_ptr)
{
    worker_arg_t *w = (worker_arg_t *)arg_ptr;
    void *mem = NULL;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t *ck = NULL;
    tr_tick_sim_t *sim = NULL;
    double t_load0 = mono_s();
    double t0, t1;
    int t, rc;

    tr_tick_profile_reset(&w->prof);
    ck = (tr_tick_checkpoint_t *)calloc(1, sizeof(*ck));
    if (!ck) {
        w->failed = 1;
        snprintf(w->err, sizeof(w->err), "out of memory allocating checkpoint");
        prof_barrier_wait(w->start_bar);
        prof_barrier_wait(w->end_bar);
        return NULL;
    }
    pthread_mutex_lock(w->load_mu);
    rc = setup_world(w->scenario, w->client, &mem, &arena, ck, &sim,
                     w->err, sizeof(w->err));
    pthread_mutex_unlock(w->load_mu);
    if (rc != 0) {
        w->failed = 1;
        free(ck);
        prof_barrier_wait(w->start_bar);
        prof_barrier_wait(w->end_bar);
        return NULL;
    }
    w->load_s = mono_s() - t_load0;

    for (t = 0; t < w->warmup; t++) {
        rc = step_one_tick(sim, w->client, (int32_t)(t + 1));
        if (rc != TR_TICK_OK) {
            w->failed = 1;
            snprintf(w->err, sizeof(w->err), "warmup tick %d failed rc=%d: %.400s",
                     t + 1, rc, sim->err);
            break;
        }
    }

    sim->profile = &w->prof;
    prof_barrier_wait(w->start_bar);
    t0 = mono_s();
    if (!w->failed) {
        for (t = 0; t < w->ticks; t++) {
            rc = step_one_tick(sim, w->client, (int32_t)(w->warmup + t + 1));
            if (rc != TR_TICK_OK) {
                w->failed = 1;
                snprintf(w->err, sizeof(w->err), "tick %d failed rc=%d: %.400s",
                         t + 1, rc, sim->err);
                break;
            }
        }
    }
    t1 = mono_s();
    w->wall_s = t1 - t0;
    prof_barrier_wait(w->end_bar);

    sim->profile = NULL;
    pthread_mutex_lock(w->load_mu);
    tr_tick_sim_free_pools(sim);
    tr_tick_checkpoint_release(ck);
    pthread_mutex_unlock(w->load_mu);
    free(ck);
    free(sim);
    free(mem);
    return NULL;
}

static int run_config(const char *scenario, int ticks, int warmup, int client,
                      int threads, int frame_skip, run_result_t *res)
{
    worker_arg_t *args;
    pthread_t *tids;
    pthread_mutex_t load_mu;
    prof_barrier_t start_bar;
    prof_barrier_t end_bar;
    double wall_t0, wall_t1;
    int i;
    int failed = 0;

    memset(res, 0, sizeof(*res));
    res->threads = threads;
    res->ticks_per_thread = ticks;

    args = (worker_arg_t *)calloc((size_t)threads, sizeof(*args));
    tids = (pthread_t *)calloc((size_t)threads, sizeof(*tids));
    if (!args || !tids) {
        fprintf(stderr, "luminite_profile: out of memory\n");
        free(args);
        free(tids);
        return -1;
    }

    pthread_mutex_init(&load_mu, NULL);
    prof_barrier_init(&start_bar, threads + 1);
    prof_barrier_init(&end_bar, threads + 1);

    for (i = 0; i < threads; i++) {
        args[i].scenario = scenario;
        args[i].ticks = ticks;
        args[i].warmup = warmup;
        args[i].client = client;
        args[i].thread_idx = i;
        args[i].load_mu = &load_mu;
        args[i].start_bar = &start_bar;
        args[i].end_bar = &end_bar;
        if (pthread_create(&tids[i], NULL, worker_main, &args[i]) != 0) {
            fprintf(stderr, "luminite_profile: pthread_create failed at %d\n", i);
            failed = 1;
            break;
        }
    }

    if (!failed) {
        prof_barrier_wait(&start_bar);
        wall_t0 = mono_s();
        prof_barrier_wait(&end_bar);
        wall_t1 = mono_s();
        res->wall_s = wall_t1 - wall_t0;
    }

    for (i = 0; i < threads; i++) {
        if (tids[i])
            pthread_join(tids[i], NULL);
        if (args[i].failed) {
            fprintf(stderr, "luminite_profile: thread %d failed: %s\n",
                    i, args[i].err);
            failed = 1;
        } else {
            tr_tick_profile_add(&res->agg, &args[i].prof);
        }
    }

    prof_barrier_destroy(&start_bar);
    prof_barrier_destroy(&end_bar);
    pthread_mutex_destroy(&load_mu);
    free(args);
    free(tids);

    if (failed)
        return -1;
    res->total_ticks = res->agg.ticks;
    if (res->wall_s > 0.0) {
        res->ticks_per_s = (double)res->total_ticks / res->wall_s;
        res->steps_per_s = res->ticks_per_s / (double)frame_skip;
    }
    return 0;
}

typedef struct {
    const char *name;
    uint64_t ns;
} phase_row_t;

static void collect_rows(const tr_tick_profile_t *p, phase_row_t rows[10])
{
    rows[0].name = "client_frame";      rows[0].ns = p->client_frame_ns;
    rows[1].name = "time_weather";      rows[1].ns = p->time_weather_ns;
    rows[2].name = "player_update";     rows[2].ns = p->player_update_ns;
    rows[3].name = "npc_update";        rows[3].ns = p->npc_update_ns;
    rows[4].name = "projectile_update"; rows[4].ns = p->projectile_update_ns;
    rows[5].name = "item_update";       rows[5].ns = p->item_update_ns;
    rows[6].name = "dust_update";       rows[6].ns = p->dust_update_ns;
    rows[7].name = "liquid_update";     rows[7].ns = p->liquid_update_ns;
    rows[8].name = "world_tile_update"; rows[8].ns = p->world_tile_update_ns;
    rows[9].name = "other";             rows[9].ns = p->other_ns;
}

static void print_human_table(const char *scenario, int client, int frame_skip,
                              const run_result_t *runs, int n_runs)
{
    int r, k;
    phase_row_t rows[10];

    printf("luminite_profile | scenario=%s | client=%d | frame_skip=%d\n",
           scenario, client, frame_skip);
    printf("\nThread Scaling Summary:\n");
    printf("%-8s %10s %10s %12s %12s %12s\n",
           "threads", "ticks", "wall_s", "us/tick", "ticks/s", "step/s");
    printf("----------------------------------------------------------------------\n");
    for (r = 0; r < n_runs; r++) {
        double us_per_tick = runs[r].total_ticks > 0
            ? (double)runs[r].agg.total_ns / (double)runs[r].total_ticks / 1000.0
            : 0.0;
        printf("%-8d %10" PRIu64 " %10.4f %12.2f %12.1f %12.1f\n",
               runs[r].threads,
               runs[r].total_ticks,
               runs[r].wall_s,
               us_per_tick,
               runs[r].ticks_per_s,
               runs[r].steps_per_s);
    }

    for (r = 0; r < n_runs; r++) {
        const tr_tick_profile_t *p = &runs[r].agg;
        double denom_ticks = p->ticks > 0 ? (double)p->ticks : 1.0;
        double denom_ns = p->total_ns > 0 ? (double)p->total_ns : 1.0;
        collect_rows(p, rows);
        printf("\nSubsystem Breakdown (threads=%d, ticks=%" PRIu64 ", wall=%.4fs, "
               "ticks/s=%.1f, step/s=%.1f):\n",
               runs[r].threads, p->ticks, runs[r].wall_s,
               runs[r].ticks_per_s, runs[r].steps_per_s);
        printf("%-20s %12s %10s\n", "phase", "us/tick", "% of tick");
        printf("----------------------------------------------\n");
        for (k = 0; k < 10; k++) {
            double us = (double)rows[k].ns / denom_ticks / 1000.0;
            double pct = 100.0 * (double)rows[k].ns / denom_ns;
            printf("%-20s %12.3f %9.2f%%\n", rows[k].name, us, pct);
        }
        printf("----------------------------------------------\n");
        printf("%-20s %12.3f %9.2f%%\n", "TOTAL",
               (double)p->total_ns / denom_ticks / 1000.0, 100.0);
    }
}

static void print_json(FILE *f, const char *scenario, int client, int ticks,
                       int frame_skip, const run_result_t *runs, int n_runs)
{
    int r, k;
    phase_row_t rows[10];

    fprintf(f, "{\n");
    fprintf(f, "  \"scenario\": \"%s\",\n", scenario);
    fprintf(f, "  \"client\": %d,\n", client);
    fprintf(f, "  \"ticks_per_thread\": %d,\n", ticks);
    fprintf(f, "  \"frame_skip\": %d,\n", frame_skip);
    fprintf(f, "  \"runs\": [\n");
    for (r = 0; r < n_runs; r++) {
        const tr_tick_profile_t *p = &runs[r].agg;
        double denom_ticks = p->ticks > 0 ? (double)p->ticks : 1.0;
        double denom_ns = p->total_ns > 0 ? (double)p->total_ns : 1.0;
        collect_rows(p, rows);
        fprintf(f, "    {\n");
        fprintf(f, "      \"threads\": %d,\n", runs[r].threads);
        fprintf(f, "      \"total_ticks\": %" PRIu64 ",\n", p->ticks);
        fprintf(f, "      \"wall_s\": %.6f,\n", runs[r].wall_s);
        fprintf(f, "      \"us_per_tick\": %.3f,\n",
                (double)p->total_ns / denom_ticks / 1000.0);
        fprintf(f, "      \"ticks_per_s\": %.2f,\n", runs[r].ticks_per_s);
        fprintf(f, "      \"steps_per_s\": %.2f,\n", runs[r].steps_per_s);
        fprintf(f, "      \"phases\": {\n");
        for (k = 0; k < 10; k++) {
            double us = (double)rows[k].ns / denom_ticks / 1000.0;
            double pct = 100.0 * (double)rows[k].ns / denom_ns;
            fprintf(f, "        \"%s\": {\"us_per_tick\": %.3f, \"pct\": %.2f}%s\n",
                    rows[k].name, us, pct, (k + 1 < 10) ? "," : "");
        }
        fprintf(f, "      }\n");
        fprintf(f, "    }%s\n", (r + 1 < n_runs) ? "," : "");
    }
    fprintf(f, "  ]\n");
    fprintf(f, "}\n");
}

static int parse_threads(const char *spec, int *out, int cap)
{
    int n = 0;
    const char *p = spec;
    while (*p && n < cap) {
        char *end = NULL;
        long v = strtol(p, &end, 10);
        if (end == p || v < 1 || v > PROF_MAX_THREADS)
            return -1;
        out[n++] = (int)v;
        if (*end == ',')
            p = end + 1;
        else if (*end == '\0')
            break;
        else
            return -1;
    }
    return n;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: luminite_profile --scenario PATH [--ticks N] [--client 0|1]\n"
            "                        [--threads K | 1,8,32] [--frame-skip 4]\n"
            "                        [--warmup N] [--json-out PATH] [--json-only]\n");
}

int main(int argc, char **argv)
{
    const char *scenario = NULL;
    const char *json_out = NULL;
    int ticks = 500;
    int warmup = 0;
    int client = 1;
    int frame_skip = 4;
    int json_only = 0;
    int thread_list[PROF_MAX_SWEEP];
    int n_threads = 0;
    run_result_t results[PROF_MAX_SWEEP];
    int i;

    thread_list[0] = 1;
    thread_list[1] = 8;
    thread_list[2] = 32;
    n_threads = 3;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) {
            scenario = argv[++i];
        } else if (strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) {
            ticks = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--warmup") == 0 && i + 1 < argc) {
            warmup = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--client") == 0 && i + 1 < argc) {
            client = atoi(argv[++i]) ? 1 : 0;
        } else if (strcmp(argv[i], "--frame-skip") == 0 && i + 1 < argc) {
            frame_skip = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            n_threads = parse_threads(argv[++i], thread_list, PROF_MAX_SWEEP);
            if (n_threads <= 0) {
                fprintf(stderr, "invalid --threads value (1..%d)\n", PROF_MAX_THREADS);
                return 2;
            }
        } else if (strcmp(argv[i], "--json-out") == 0 && i + 1 < argc) {
            json_out = argv[++i];
        } else if (strcmp(argv[i], "--json-only") == 0) {
            json_only = 1;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage();
            return 0;
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            usage();
            return 2;
        }
    }

    if (!scenario || ticks <= 0 || frame_skip <= 0 || warmup < 0) {
        usage();
        return 2;
    }

    for (i = 0; i < n_threads; i++) {
        if (run_config(scenario, ticks, warmup, client, thread_list[i],
                       frame_skip, &results[i]) != 0)
            return 1;
    }

    if (json_only) {
        print_json(stdout, scenario, client, ticks, frame_skip, results, n_threads);
    } else {
        print_human_table(scenario, client, frame_skip, results, n_threads);
        printf("\nJSON:\n");
        print_json(stdout, scenario, client, ticks, frame_skip, results, n_threads);
    }

    if (json_out) {
        FILE *jf = fopen(json_out, "w");
        if (!jf) {
            fprintf(stderr, "luminite_profile: cannot write %s: %s\n",
                    json_out, strerror(errno));
            return 1;
        }
        print_json(jf, scenario, client, ticks, frame_skip, results, n_threads);
        fclose(jf);
    }
    return 0;
}
