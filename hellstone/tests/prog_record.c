/*
 * prog_record: multi-seed legal progression .lbc trajectory recorder and
 * parallel-vs-serial env_mode=1 parity gate.
 */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "terraria/mt_env.h"
#include "terraria/prog_env.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#include "prog_teacher.h"

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

#define PR_ARENA ((size_t)3 * 1024 * 1024 * 1024)

typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t num_eps;
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t act_sizes[8];
    uint32_t reserved;
    uint64_t total_frames;
} lbc_header_t;

_Static_assert(sizeof(lbc_header_t) == 64, "lbc_header_t must be 64 bytes");

static const uint32_t k_prog_act_sizes[8] = {3, 3, 3, 16, 10, TR_PROG_CRAFT_COUNT + 1, 0, 0};

static double pr_now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static uint64_t pr_rng_next(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *s = x;
    return x * 0x2545F4914F6CDD1DULL;
}

static float pr_rng_f01(uint64_t *s)
{
    return (float)(pr_rng_next(s) >> 40) * (1.0f / 16777216.0f);
}

static int dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int ensure_default_scenarios(const char *base_scen, const char *s2_scen)
{
    if (!dir_exists(base_scen)) {
        fprintf(stderr, "FAIL missing base-v2 scenario: %s\n", base_scen);
        return -1;
    }
    if (!dir_exists(s2_scen)) {
        char cmd[4096];
        int rc;
        snprintf(cmd, sizeof(cmd),
                 "mkdir -p %s/out/progression-check && "
                 "%s/out/hellstone/worldgen_scen --template %s --seed 2 "
                 "--out %s/out/progression-check/s2 >/dev/null",
                 LUMINITE_ROOT, LUMINITE_ROOT, base_scen, LUMINITE_ROOT);
        rc = system(cmd);
        if (rc != 0 || !dir_exists(s2_scen)) {
            fprintf(stderr, "FAIL could not generate s2 scenario at %s\n", s2_scen);
            return -1;
        }
    }
    return 0;
}

/* Trace view of the actor tile grid, one character per tile code; the
 * grid center (the tile holding the player center) prints as '@'. */
static void print_grid(const float *obs)
{
    static const struct { float v; char c; } k_codes[] = {
        {TR_PROG_TILE_AIR, '.'}, {TR_PROG_TILE_FOLIAGE, ','}, {TR_PROG_TILE_SOFT, 'd'},
        {TR_PROG_TILE_PLATFORM, '='}, {TR_PROG_TILE_STONE, 's'}, {TR_PROG_TILE_TREE, 'T'},
        {TR_PROG_TILE_SPECIAL, 'C'}, {TR_PROG_TILE_ORE, 'o'}, {TR_PROG_TILE_IRON_ORE, 'i'},
        {TR_PROG_TILE_BENCH, 'B'},
        {TR_PROG_TILE_FURNACE, 'F'}, {TR_PROG_TILE_ANVIL, 'A'}, {TR_PROG_TILE_SOLID, '#'},
        {TR_PROG_TILE_WATER, '~'}, {TR_PROG_TILE_LAVA, 'L'}
    };
    int x;
    int y;
    size_t k;
    for (y = 0; y < TR_PROG_GRID_H; y++) {
        char line[TR_PROG_GRID_W + 1];
        for (x = 0; x < TR_PROG_GRID_W; x++) {
            float v = obs[y * TR_PROG_GRID_W + x];
            char c = '?';
            for (k = 0; k < sizeof(k_codes) / sizeof(k_codes[0]); k++) {
                if (fabsf(v - k_codes[k].v) < 0.02f)
                    c = k_codes[k].c;
            }
            if (x == TR_PROG_GRID_W / 2 && y == TR_PROG_GRID_H / 2)
                c = '@';
            line[x] = c;
        }
        line[TR_PROG_GRID_W] = 0;
        printf("  |%s|\n", line);
    }
}

/* ---- scripted legal teacher (prog_teacher.h) ----------------------- */

typedef struct {
    pt_teacher_t pt;
    int32_t frame_skip;
    int32_t max_ticks;
    int32_t stall_ticks;
} teacher_t;

static void teacher_reset(teacher_t *tc, uint64_t *rng, int32_t frame_skip, int32_t max_ticks,
                          int32_t stall_ticks)
{
    /* Variants: random first walk direction and wood target so the policy
     * does not memorize one seed layout. rng NULL = deterministic. */
    int dir = 1;
    int wood_target = 48;
    if (rng) {
        /* 48..60 wood: a short daytime chop so the player is underground
         * before nightfall. Bench 10 + Sword 7 on the surface keeps >= 18 for
         * the underground Bench, Furnace and torches; the Bow and Wood Helmet
         * only when the chop ran long enough to keep that reserve. */
        dir = (pr_rng_next(rng) & 1u) ? 1 : -1;
        wood_target = 48 + (int)(pr_rng_next(rng) % 13u);
    }
    pt_reset(&tc->pt, dir, wood_target);
    tc->frame_skip = frame_skip > 0 ? frame_skip : 1;
    tc->max_ticks = max_ticks;
    tc->stall_ticks = stall_ticks;
}

/* DAgger-style execution jitter: clean_act is the teacher's label for this
 * observation (what the dataset records); exec_act is what the env runs. With
 * probability noise one head of exec_act is replaced by a uniform random
 * value, so the recorded states include off-policy slips (wrong hotbar slot,
 * a bad step or jump) while every label stays the clean teacher action. */
static void teacher_act(teacher_t *tc, const float obs[TR_PROG_OBS],
                        const float info[TR_MT_INFO], float noise, uint64_t *rng,
                        int32_t clean_act[TR_PROG_ACT], int32_t exec_act[TR_PROG_ACT])
{
    pt_view_t v;
    v.milestones = (uint32_t)info[1];
    v.cx = info[2] * 16.0f;
    v.cy = info[3] * 16.0f;
    v.ticks = (int32_t)info[14];
    v.max_ticks = tc->max_ticks;
    v.stall_ticks = tc->stall_ticks;
    pt_act(&tc->pt, obs, &v, clean_act);
    if (exec_act != clean_act)
        memcpy(exec_act, clean_act, sizeof(int32_t) * TR_PROG_ACT);
    if (noise > 0.0f && rng != NULL && pr_rng_f01(rng) < noise) {
        /* Jitter movement/jump/use/aim/hotbar (heads 0..4), never craft (head 5)
         * so random craft noise cannot burn the wood reserve before Furnace. */
        int h = (int)(pr_rng_next(rng) % 5u);
        exec_act[h] = (int)(pr_rng_next(rng) % (uint64_t)k_prog_act_sizes[h]);
    }
}

/* ---- .lbc recorder --------------------------------------------------- */

static int verify_lbc_file(const char *path, uint32_t want_eps, uint64_t *out_frames)
{
    FILE *f = fopen(path, "rb");
    lbc_header_t hdr;
    int64_t *offs;
    struct stat st;
    uint64_t expected_sz;
    int h;

    if (!f) {
        fprintf(stderr, "FAIL verify_lbc_file open %s\n", path);
        return -1;
    }
    if (fread(&hdr, sizeof(hdr), 1, f) != 1) {
        fclose(f);
        fprintf(stderr, "FAIL verify_lbc_file header read\n");
        return -1;
    }
    if (memcmp(hdr.magic, "LBC1", 4) != 0 || hdr.version != 1
        || hdr.obs_dim != TR_MT_PROG_OBS || hdr.num_atns != TR_MT_ACT
        || (want_eps > 0 && hdr.num_eps != want_eps)) {
        fclose(f);
        fprintf(stderr, "FAIL verify_lbc_file bad header\n");
        return -1;
    }
    for (h = 0; h < TR_MT_ACT; h++) {
        if (hdr.act_sizes[h] != k_prog_act_sizes[h]) {
            fclose(f);
            fprintf(stderr, "FAIL verify_lbc_file bad act_sizes[%d]\n", h);
            return -1;
        }
    }
    offs = (int64_t *)malloc((size_t)(hdr.num_eps + 1) * sizeof(int64_t));
    if (!offs || fread(offs, sizeof(int64_t), (size_t)hdr.num_eps + 1, f) != hdr.num_eps + 1) {
        free(offs);
        fclose(f);
        fprintf(stderr, "FAIL verify_lbc_file offs read\n");
        return -1;
    }
    if (offs[0] != 0 || (uint64_t)offs[hdr.num_eps] != hdr.total_frames) {
        free(offs);
        fclose(f);
        fprintf(stderr, "FAIL verify_lbc_file offs mismatch\n");
        return -1;
    }
    free(offs);
    fclose(f);
    if (stat(path, &st) != 0) {
        fprintf(stderr, "FAIL verify_lbc_file stat\n");
        return -1;
    }
    expected_sz = sizeof(lbc_header_t)
        + (uint64_t)(hdr.num_eps + 1) * sizeof(int64_t)
        + hdr.total_frames * ((uint64_t)TR_MT_PROG_OBS * sizeof(float) + TR_MT_ACT);
    if ((uint64_t)st.st_size != expected_sz) {
        fprintf(stderr, "FAIL verify_lbc_file size=%llu expected=%llu\n",
                (unsigned long long)st.st_size, (unsigned long long)expected_sz);
        return -1;
    }
    if (out_frames)
        *out_frames = hdr.total_frames;
    return 0;
}

static int record_episodes(const char *out_path, const char *const *scenarios, int n_scen,
                           int n_envs, int n_eps, int max_steps, int stall_steps, int frame_skip,
                           uint64_t seed, float noise, int min_milestones, int trace_env)
{
    tr_mt_cfg_t cfg;
    tr_mt_pool_t *p;
    float *obs;
    float *critic;
    float *info;
    int32_t *acts;   /* executed (possibly jittered) actions sent to the env */
    int32_t *labels; /* clean teacher labels written to the .lbc */
    int32_t *done;
    int32_t *err;
    int32_t *steps;
    teacher_t *teachers;
    size_t cap = (size_t)max_steps + 4;
    float **ep_obs;
    uint8_t **ep_act;
    int32_t *ep_len;
    int64_t *offs;
    uint8_t *all_act;
    lbc_header_t hdr;
    char tmp_path[1024];
    FILE *f;
    int done_eps = 0;
    int64_t frames = 0;
    double sum_milestones = 0.0;
    double sum_rew = 0.0;
    double *ep_rew;
    uint64_t rng = seed * 7919ULL + 1ULL;
    uint32_t rung_hits[TR_PROG_MILESTONE_COUNT] = {0};
    int err_eps = 0;
    int filtered_eps = 0;
    int64_t filtered_frames = 0;
    int64_t jitter_frames = 0;
    double t0;
    double wall;
    int i;
    int g;
    int rc = 0;

    tr_mt_cfg_default(&cfg);
    cfg.scenarios = scenarios;
    cfg.n_scenarios = n_scen;
    cfg.n_envs = n_envs;
    cfg.n_groups = n_envs >= 2 ? 2 : 1;
    cfg.frame_skip = frame_skip;
    cfg.max_steps = max_steps;
    cfg.stall_steps = stall_steps;
    cfg.seed = seed;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;

    p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL tr_mt_create: %s\n", tr_mt_last_error());
        return 1;
    }
    if (tr_mt_obs_dim(p) != TR_MT_PROG_OBS || tr_mt_critic_dim(p) != TR_MT_PROG_CRITIC_OBS
        || tr_mt_info_dim(p) != TR_MT_INFO || tr_mt_act_dim(p) != TR_MT_ACT) {
        fprintf(stderr, "FAIL bad dims obs=%d critic=%d info=%d act=%d\n",
                tr_mt_obs_dim(p), tr_mt_critic_dim(p), tr_mt_info_dim(p), tr_mt_act_dim(p));
        tr_mt_destroy(p);
        return 1;
    }

    obs = (float *)calloc((size_t)n_envs * TR_MT_PROG_OBS, sizeof(float));
    critic = (float *)calloc((size_t)n_envs * TR_MT_PROG_CRITIC_OBS, sizeof(float));
    info = (float *)calloc((size_t)n_envs * TR_MT_INFO, sizeof(float));
    acts = (int32_t *)calloc((size_t)n_envs * TR_MT_ACT, sizeof(int32_t));
    labels = (int32_t *)calloc((size_t)n_envs * TR_MT_ACT, sizeof(int32_t));
    done = (int32_t *)calloc((size_t)n_envs, sizeof(int32_t));
    err = (int32_t *)calloc((size_t)n_envs, sizeof(int32_t));
    steps = (int32_t *)calloc((size_t)n_envs, sizeof(int32_t));
    teachers = (teacher_t *)calloc((size_t)n_envs, sizeof(teacher_t));
    ep_obs = (float **)calloc((size_t)n_envs, sizeof(float *));
    ep_act = (uint8_t **)calloc((size_t)n_envs, sizeof(uint8_t *));
    ep_len = (int32_t *)calloc((size_t)n_envs, sizeof(int32_t));
    ep_rew = (double *)calloc((size_t)n_envs, sizeof(double));
    offs = (int64_t *)calloc((size_t)n_eps + 1, sizeof(int64_t));
    all_act = (uint8_t *)malloc((size_t)n_eps * cap * TR_MT_ACT);

    for (i = 0; i < n_envs; i++) {
        ep_obs[i] = (float *)malloc(cap * TR_MT_PROG_OBS * sizeof(float));
        ep_act[i] = (uint8_t *)malloc(cap * TR_MT_ACT);
    }

    if (tr_mt_reset_all_ex(p, obs, critic, info) != 0) {
        fprintf(stderr, "FAIL tr_mt_reset_all_ex: %s\n", tr_mt_last_error());
        tr_mt_destroy(p);
        return 1;
    }
    for (i = 0; i < n_envs; i++)
        teacher_reset(&teachers[i], &rng, frame_skip, max_steps * frame_skip,
                      stall_steps * frame_skip);

    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", out_path);
    f = fopen(tmp_path, "wb");
    if (!f) {
        perror("fopen");
        tr_mt_destroy(p);
        return 1;
    }
    memset(&hdr, 0, sizeof(hdr));
    fwrite(&hdr, sizeof(hdr), 1, f);
    fwrite(offs, sizeof(int64_t), (size_t)n_eps + 1, f);

    t0 = pr_now_s();
    while (done_eps < n_eps) {
        for (i = 0; i < n_envs; i++) {
            const float *cur_info = ep_len[i] == 0 ? tr_mt_env_info(p, i) : &info[i * TR_MT_INFO];
            teacher_act(&teachers[i], &obs[i * TR_MT_PROG_OBS], cur_info,
                        noise, &rng, &labels[i * TR_MT_ACT], &acts[i * TR_MT_ACT]);
            if (i == trace_env && ep_len[i] % 10 == 0) {
                const int32_t *a = &acts[i * TR_MT_ACT];
                printf("TRACE t=%d mode=%d dir=%d pos=(%.1f,%.1f) ms=0x%05x act=%d,%d,%d,%d,%d,%d "
                       "wood=%.0f stone=%.0f ore=%.0f life=%.0f depth=%.0f\n",
                       ep_len[i], teachers[i].pt.mode, teachers[i].pt.dir,
                       (double)cur_info[2], (double)cur_info[3], (unsigned)cur_info[1],
                       a[0], a[1], a[2], a[3], a[4], a[5], (double)cur_info[7],
                       (double)cur_info[8], (double)cur_info[9], (double)cur_info[4],
                       (double)(obs[i * TR_MT_PROG_OBS + TR_PROG_OBS_PSTATE + 9] * 100.0f));
                if (ep_len[i] % 50 == 0) {
                    const float *o = &obs[i * TR_MT_PROG_OBS];
                    int k;
                    printf("  hotbar");
                    for (k = 0; k < TR_PROG_HOTBAR; k++)
                        printf(" %.2f:%.0f", (double)o[PT_OBS_HOTBAR + 2 * k],
                               (double)(o[PT_OBS_HOTBAR + 2 * k + 1] * 99.0f));
                    printf("  mats");
                    for (k = 0; k < TR_PROG_MAT_TOTALS; k++)
                        printf(" %d", pt_mat(o, k));
                    printf("  craft");
                    for (k = 1; k <= TR_PROG_CRAFT_COUNT; k++)
                        printf("%d", pt_craftable(o, k));
                    printf("  mem");
                    for (k = 0; k < TR_PROG_MEM_FEAT; k++)
                        printf(" %.2f", (double)o[TR_PROG_OBS_MEM + k]);
                    printf("  iron ore=%d bars=%d mem=%.2f,%.2f,%.0f", pt_iron_ore(o),
                           pt_iron_bars(o), (double)o[TR_PROG_OBS_IRON + 2],
                           (double)o[TR_PROG_OBS_IRON + 3], (double)o[TR_PROG_OBS_IRON + 4]);
                    printf("\n");
                    print_grid(o);
                }
            }
            if (ep_len[i] < (int32_t)cap) {
                int h;
                memcpy(ep_obs[i] + (size_t)ep_len[i] * TR_MT_PROG_OBS,
                       &obs[i * TR_MT_PROG_OBS], TR_MT_PROG_OBS * sizeof(float));
                for (h = 0; h < TR_MT_ACT; h++)
                    ep_act[i][ep_len[i] * TR_MT_ACT + h] = (uint8_t)labels[i * TR_MT_ACT + h];
                if (memcmp(&labels[i * TR_MT_ACT], &acts[i * TR_MT_ACT],
                           TR_MT_ACT * sizeof(int32_t)) != 0)
                    jitter_frames++;
                ep_len[i]++;
            }
        }
        for (g = 0; g < cfg.n_groups; g++) {
            int gs = tr_mt_group_start(p, g);
            int ge = g + 1 < cfg.n_groups ? tr_mt_group_start(p, g + 1) : n_envs;
            if (tr_mt_submit_range(p, g, gs, ge - gs, acts, NULL) != 0) {
                fprintf(stderr, "FAIL submit_range: %s\n", tr_mt_last_error());
                rc = 1;
                break;
            }
        }
        if (rc != 0)
            break;
        for (g = 0; g < cfg.n_groups; g++) {
            if (tr_mt_wait_group_ex(p, g, obs, critic, info, done, err, steps) != 0) {
                fprintf(stderr, "FAIL wait_group_ex: %s\n", tr_mt_last_error());
                rc = 1;
                break;
            }
        }
        if (rc != 0)
            break;
        for (i = 0; i < n_envs && done_eps < n_eps; i++) {
            if (err[i] != 0) {
                /* The env failed closed (1 = UNIMPLEMENTED path): drop the
                 * episode from the dataset, count it, and keep recording. */
                printf("ERRDROP env=%d err=%d step=%d len=%d ms=0x%05x\n", i, err[i], steps[i],
                       ep_len[i], (unsigned)info[i * TR_MT_INFO + 1]);
                fflush(stdout);
                err_eps++;
                if (err_eps > n_eps / 4 + 1) {
                    fprintf(stderr, "FAIL %d errored episodes\n", err_eps);
                    rc = 1;
                    break;
                }
                ep_len[i] = 0;
                ep_rew[i] = 0.0;
                teacher_reset(&teachers[i], &rng, frame_skip, max_steps * frame_skip,
                              stall_steps * frame_skip);
                continue;
            }
            ep_rew[i] += (double)info[i * TR_MT_INFO + 0];
            if (done[i] && min_milestones > 0
                && __builtin_popcount((uint32_t)info[i * TR_MT_INFO + 1]) < min_milestones) {
                /* Below --min-milestones (early drown/death): not recorded. */
                printf("FILTER env=%d len=%d ms=0x%05x n=%d\n", i, ep_len[i],
                       (unsigned)info[i * TR_MT_INFO + 1],
                       __builtin_popcount((uint32_t)info[i * TR_MT_INFO + 1]));
                fflush(stdout);
                filtered_eps++;
                filtered_frames += ep_len[i];
                if (filtered_eps > 4 * n_eps + 64) {
                    fprintf(stderr, "FAIL %d episodes below --min-milestones %d\n",
                            filtered_eps, min_milestones);
                    rc = 1;
                    break;
                }
                ep_len[i] = 0;
                ep_rew[i] = 0.0;
                teacher_reset(&teachers[i], &rng, frame_skip, max_steps * frame_skip,
                              stall_steps * frame_skip);
                continue;
            }
            if (done[i]) {
                uint32_t ms = (uint32_t)info[i * TR_MT_INFO + 1];
                int b;
                sum_milestones += (double)__builtin_popcount(ms);
                sum_rew += ep_rew[i];
                for (b = 0; b < TR_PROG_MILESTONE_COUNT; b++)
                    rung_hits[b] += (ms >> b) & 1u;
                /* Iron/Lead held in the episode's last recorded frame. */
                const float *lo = ep_len[i] > 0 && ep_len[i] <= (int32_t)cap
                    ? ep_obs[i] + (size_t)(ep_len[i] - 1) * TR_MT_PROG_OBS : NULL;
                printf("EP %d env=%d len=%d ms=0x%05x n=%d rew=%.2f ore=%.0f wood=%.0f "
                       "stone=%.0f torch=%.0f gel=%.0f iron_ore=%d iron_bars=%d\n",
                       done_eps, i, ep_len[i], (unsigned)ms, __builtin_popcount(ms),
                       ep_rew[i], (double)info[i * TR_MT_INFO + 9],
                       (double)info[i * TR_MT_INFO + 7], (double)info[i * TR_MT_INFO + 8],
                       (double)info[i * TR_MT_INFO + 19], (double)info[i * TR_MT_INFO + 20],
                       lo ? pt_iron_ore(lo) : -1, lo ? pt_iron_bars(lo) : -1);
                fflush(stdout);
                fwrite(ep_obs[i], sizeof(float), (size_t)ep_len[i] * TR_MT_PROG_OBS, f);
                memcpy(all_act + (size_t)frames * TR_MT_ACT, ep_act[i],
                       (size_t)ep_len[i] * TR_MT_ACT);
                frames += ep_len[i];
                offs[done_eps + 1] = frames;
                done_eps++;
                ep_len[i] = 0;
                ep_rew[i] = 0.0;
                teacher_reset(&teachers[i], &rng, frame_skip, max_steps * frame_skip,
                              stall_steps * frame_skip);
            }
        }
        if (rc != 0)
            break;
    }

    wall = pr_now_s() - t0;
    if (rc == 0) {
        struct stat st;
        fwrite(all_act, 1, (size_t)frames * TR_MT_ACT, f);
        memcpy(hdr.magic, "LBC1", 4);
        hdr.version = 1;
        hdr.num_eps = (uint32_t)done_eps;
        hdr.obs_dim = TR_MT_PROG_OBS;
        hdr.num_atns = TR_MT_ACT;
        memcpy(hdr.act_sizes, k_prog_act_sizes, sizeof(hdr.act_sizes));
        hdr.total_frames = (uint64_t)frames;
        fseek(f, 0, SEEK_SET);
        fwrite(&hdr, sizeof(hdr), 1, f);
        fwrite(offs, sizeof(int64_t), (size_t)n_eps + 1, f);
        fclose(f);
        if (rename(tmp_path, out_path) != 0) {
            perror("rename");
            rc = 1;
        } else if (verify_lbc_file(out_path, (uint32_t)done_eps, NULL) != 0) {
            rc = 1;
        } else {
            stat(out_path, &st);
            printf("RECORD path=%s eps=%d scenarios=%d frames=%lld wall_s=%.2f "
                   "frames_per_s=%.1f mean_milestones=%.2f mean_rew=%.2f bytes=%lld err_dropped=%d "
                   "noise=%.3f min_milestones=%d filtered_eps=%d filtered_frames=%lld "
                   "jittered_steps=%lld\n",
                   out_path, done_eps, n_scen, (long long)frames, wall,
                   wall > 0.0 ? (double)frames / wall : 0.0,
                   done_eps > 0 ? sum_milestones / (double)done_eps : 0.0,
                   done_eps > 0 ? sum_rew / (double)done_eps : 0.0,
                   (long long)st.st_size, err_eps, (double)noise, min_milestones,
                   filtered_eps, (long long)filtered_frames, (long long)jitter_frames);
            {
                static const char *k_names[TR_PROG_MILESTONE_COUNT] = {
                    "wood1", "wood10", "craft_bench", "place_bench", "stone20",
                    "mine_ore", "craft_torch", "craft_furnace", "craft_sword",
                    "kill_hostile", "place_furnace", "metal_bar", "craft_anvil",
                    "place_anvil", "metal_pick", "craft_bow", "armor", "life_crystal",
                    "boss_summon", "kill_boss"
                };
                int b;
                for (b = 0; b < TR_PROG_MILESTONE_COUNT; b++)
                    printf("RUNG %2d %-14s %u/%d %.1f%%\n", b, k_names[b], rung_hits[b],
                           done_eps, done_eps > 0 ? 100.0 * rung_hits[b] / done_eps : 0.0);
            }
        }
    } else {
        fclose(f);
        remove(tmp_path);
    }

    tr_mt_destroy(p);
    for (i = 0; i < n_envs; i++) {
        free(ep_obs[i]);
        free(ep_act[i]);
    }
    free(ep_obs);
    free(ep_act);
    free(ep_len);
    free(ep_rew);
    free(offs);
    free(all_act);
    free(obs);
    free(critic);
    free(info);
    free(acts);
    free(labels);
    free(done);
    free(err);
    free(steps);
    free(teachers);
    return rc;
}

/* ---- self-test: 16 envs x 200 steps bit-exact parity + lbc check ----- */

static int32_t st_initial_seed(uint64_t base_seed, int32_t i)
{
    uint64_t z;
    if (base_seed == 0)
        return 0;
    z = base_seed * 0x2545F4914F6CDD1DULL + (uint64_t)(uint32_t)i * 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return (int32_t)(1 + (z % 2147483646ULL));
}

static int run_self_test(const char *const *scenarios, int n_scen)
{
    enum { ST_ENVS = 16, ST_STEPS = 200, ST_FS = 4, ST_GROUPS = 2 };
    const uint64_t seed = 12345ULL;
    tr_mt_cfg_t cfg;
    tr_mt_pool_t *p;
    float *obs;
    float *critic;
    float *info;
    int32_t *acts;
    int32_t *done;
    int32_t *err;
    int32_t *steps;
    teacher_t *teachers;
    int32_t *action_log;
    int s;
    int i;
    int g;
    uint32_t max_ms = 0;
    int critic_nonzero = 0;
    void *mem;
    tr_tick_sim_t *sim;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t pst;
    uint64_t lbc_frames = 0;

    tr_mt_cfg_default(&cfg);
    cfg.scenarios = scenarios;
    cfg.n_scenarios = n_scen;
    cfg.n_envs = ST_ENVS;
    cfg.n_groups = ST_GROUPS;
    cfg.frame_skip = ST_FS;
    cfg.max_steps = ST_STEPS + 50;
    cfg.seed = seed;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;

    p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL self-test tr_mt_create: %s\n", tr_mt_last_error());
        return 1;
    }
    obs = (float *)calloc((size_t)ST_ENVS * TR_MT_PROG_OBS, sizeof(float));
    critic = (float *)calloc((size_t)ST_ENVS * TR_MT_PROG_CRITIC_OBS, sizeof(float));
    info = (float *)calloc((size_t)ST_ENVS * TR_MT_INFO, sizeof(float));
    acts = (int32_t *)calloc((size_t)ST_ENVS * TR_MT_ACT, sizeof(int32_t));
    done = (int32_t *)calloc((size_t)ST_ENVS, sizeof(int32_t));
    err = (int32_t *)calloc((size_t)ST_ENVS, sizeof(int32_t));
    steps = (int32_t *)calloc((size_t)ST_ENVS, sizeof(int32_t));
    teachers = (teacher_t *)calloc((size_t)ST_ENVS, sizeof(teacher_t));
    action_log = (int32_t *)calloc((size_t)ST_ENVS * ST_STEPS * TR_MT_ACT, sizeof(int32_t));

    if (tr_mt_reset_all_ex(p, obs, critic, info) != 0) {
        fprintf(stderr, "FAIL self-test reset_all_ex\n");
        tr_mt_destroy(p);
        return 1;
    }
    for (i = 0; i < ST_ENVS; i++)
        teacher_reset(&teachers[i], NULL, ST_FS, (ST_STEPS + 50) * ST_FS, 0);

    for (s = 0; s < ST_STEPS; s++) {
        for (i = 0; i < ST_ENVS; i++) {
            teacher_act(&teachers[i], &obs[i * TR_MT_PROG_OBS], &info[i * TR_MT_INFO],
                        0.0f, NULL, &acts[i * TR_MT_ACT], &acts[i * TR_MT_ACT]);
            memcpy(&action_log[((size_t)i * ST_STEPS + (size_t)s) * TR_MT_ACT],
                   &acts[i * TR_MT_ACT], TR_MT_ACT * sizeof(int32_t));
        }
        for (g = 0; g < ST_GROUPS; g++) {
            int gs = tr_mt_group_start(p, g);
            int ge = g + 1 < ST_GROUPS ? tr_mt_group_start(p, g + 1) : ST_ENVS;
            if (tr_mt_submit_range(p, g, gs, ge - gs, acts, NULL) != 0) {
                fprintf(stderr, "FAIL self-test submit_range\n");
                tr_mt_destroy(p);
                return 1;
            }
        }
        for (g = 0; g < ST_GROUPS; g++) {
            if (tr_mt_wait_group_ex(p, g, obs, critic, info, done, err, steps) != 0) {
                fprintf(stderr, "FAIL self-test wait_group_ex\n");
                tr_mt_destroy(p);
                return 1;
            }
        }
        for (i = 0; i < ST_ENVS; i++) {
            uint32_t ms = (uint32_t)info[i * TR_MT_INFO + 1];
            int k;
            if (err[i] != 0) {
                fprintf(stderr, "FAIL self-test env %d err=%d step=%d\n", i, err[i], s);
                tr_mt_destroy(p);
                return 1;
            }
            max_ms |= ms;
            for (k = 0; k < TR_MT_PROG_CRITIC_OBS; k++) {
                if (critic[i * TR_MT_PROG_CRITIC_OBS + k] != 0.0f)
                    critic_nonzero = 1;
            }
        }
    }

    if (!critic_nonzero || max_ms == 0) {
        fprintf(stderr, "FAIL self-test critic_nonzero=%d max_ms=0x%x\n",
                critic_nonzero, (unsigned)max_ms);
        tr_mt_destroy(p);
        return 1;
    }

    /* Serial reference parity check for all 16 envs. */
    mem = malloc(PR_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    for (i = 0; i < ST_ENVS; i++) {
        char ebuf[512];
        float s_obs[TR_PROG_OBS];
        float s_cobs[TR_PROG_CRITIC_OBS];
        const char *scen = scenarios[i % n_scen];
        int32_t eseed = st_initial_seed(seed, i);

        tr_ck_arena_init(&arena, mem, PR_ARENA);
        tr_tick_checkpoint_init(&ck);
        tr_tick_sim_init(sim);
        ebuf[0] = 0;
        if (tr_tick_checkpoint_load(scen, &arena, &ck, ebuf, sizeof(ebuf)) != TR_CK_OK
            || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
            || tr_prog_setup(sim, &ck, &pst, (ST_STEPS + 50) * ST_FS) != TR_TICK_OK) {
            fprintf(stderr, "FAIL serial load env %d\n", i);
            free(mem);
            free(sim);
            tr_mt_destroy(p);
            return 1;
        }
        if (eseed != 0)
            tr_rng_stream_seed(&sim->main_rand, eseed);
        /* Observe exactly when mt_env does (episode start, after every
         * step): the critic's nearest-tile cache and the actor's
         * explored-map memory depend on that cadence. */
        tr_prog_set_stall_ticks(&pst, 0);
        tr_prog_observe_actor(sim, &pst, s_obs);
        tr_prog_observe_critic(sim, &pst, s_cobs);

        for (s = 0; s < ST_STEPS; s++) {
            int32_t tick_act[TR_PROG_ACT];
            int k;
            memcpy(tick_act, &action_log[((size_t)i * ST_STEPS + (size_t)s) * TR_MT_ACT],
                   sizeof(tick_act));
            for (k = 0; k < ST_FS; k++) {
                if (k > 0)
                    tick_act[5] = TR_PROG_CRAFT_NONE;
                if (tr_prog_step(sim, &pst, tick_act) != TR_TICK_OK) {
                    fprintf(stderr, "FAIL serial step env %d step %d\n", i, s);
                    free(mem);
                    free(sim);
                    tr_mt_destroy(p);
                    return 1;
                }
                (void)tr_prog_reward(sim, &pst, 1);
            }
            tr_prog_observe_actor(sim, &pst, s_obs);
            tr_prog_observe_critic(sim, &pst, s_cobs);
        }

        if (memcmp(s_obs, &obs[i * TR_MT_PROG_OBS], sizeof(s_obs)) != 0) {
            fprintf(stderr, "FAIL parity obs mismatch env %d\n", i);
            free(mem);
            free(sim);
            tr_mt_destroy(p);
            return 1;
        }
        if (memcmp(s_cobs, &critic[i * TR_MT_PROG_CRITIC_OBS], sizeof(s_cobs)) != 0) {
            fprintf(stderr, "FAIL parity critic_obs mismatch env %d\n", i);
            free(mem);
            free(sim);
            tr_mt_destroy(p);
            return 1;
        }
        if ((uint32_t)info[i * TR_MT_INFO + 1] != pst.milestones) {
            fprintf(stderr, "FAIL parity milestones mismatch env %d\n", i);
            free(mem);
            free(sim);
            tr_mt_destroy(p);
            return 1;
        }
    }
    free(mem);
    free(sim);
    tr_mt_destroy(p);
    free(obs);
    free(critic);
    free(info);
    free(acts);
    free(done);
    free(err);
    free(steps);
    free(teachers);
    free(action_log);

    /* Verify .lbc recording & header/frame counts. */
    if (record_episodes("/tmp/h6_selftest.lbc", scenarios, n_scen, 4, 4, 25, 0, 4, 7, 0.05f, 0, -1) != 0) {
        remove("/tmp/h6_selftest.lbc");
        return 1;
    }
    if (verify_lbc_file("/tmp/h6_selftest.lbc", 4, &lbc_frames) != 0) {
        remove("/tmp/h6_selftest.lbc");
        return 1;
    }
    remove("/tmp/h6_selftest.lbc");

    printf("PASS prog_record --self-test: %d/%d bit-exact env_mode=1 parity "
           "(max_ms=0x%03x, critic_nonzero=%d, lbc_frames=%llu, 0 errors)\n",
           ST_ENVS, ST_ENVS, (unsigned)max_ms, critic_nonzero,
           (unsigned long long)lbc_frames);
    return 0;
}

/* ---- skip-light A/B: the teacher on two RL fast-path pools ------------- */

/* Both pools run liquid_radius 200, skip_dust 1, skip_dirty 1; pool B adds
 * skip_light 1. Each pool's teacher acts on its own observations, so any
 * gameplay effect of the skipped presentation passes shows as a diverging
 * observation, critic observation, info row or milestone mask. */
static int run_skip_light_ab(const char *const *scenarios, int n_scen, int ab_steps)
{
    enum { AB_ENVS = 16, AB_FS = 4, AB_GROUPS = 2 };
    tr_mt_pool_t *pool[2];
    float *obs[2], *critic[2], *info[2];
    int32_t *acts[2], *done[2], *err[2], *steps[2];
    teacher_t *teachers[2];
    uint32_t ms_or[2] = { 0, 0 };
    uint32_t env_ms[2][AB_ENVS];
    int first_div = -1;
    int k, s, i, g;
    int errs = 0;
    double wall[2] = { 0.0, 0.0 };

    memset(env_ms, 0, sizeof(env_ms));
    for (k = 0; k < 2; k++) {
        tr_mt_cfg_t cfg;
        tr_mt_cfg_default(&cfg);
        cfg.scenarios = scenarios;
        cfg.n_scenarios = n_scen;
        cfg.n_envs = AB_ENVS;
        cfg.n_groups = AB_GROUPS;
        cfg.frame_skip = AB_FS;
        cfg.max_steps = ab_steps + 50;
        cfg.seed = 12345ULL;
        cfg.env_mode = TR_MT_MODE_PROGRESSION;
        cfg.liquid_radius = 200;
        cfg.skip_dust = 1;
        cfg.skip_dirty = 1;
        cfg.skip_light = k;
        pool[k] = tr_mt_create(&cfg);
        if (!pool[k]) {
            fprintf(stderr, "FAIL skip-light-ab tr_mt_create skip_light=%d: %s\n", k,
                    tr_mt_last_error());
            return 1;
        }
        obs[k] = (float *)calloc((size_t)AB_ENVS * TR_MT_PROG_OBS, sizeof(float));
        critic[k] = (float *)calloc((size_t)AB_ENVS * TR_MT_PROG_CRITIC_OBS, sizeof(float));
        info[k] = (float *)calloc((size_t)AB_ENVS * TR_MT_INFO, sizeof(float));
        acts[k] = (int32_t *)calloc((size_t)AB_ENVS * TR_MT_ACT, sizeof(int32_t));
        done[k] = (int32_t *)calloc((size_t)AB_ENVS, sizeof(int32_t));
        err[k] = (int32_t *)calloc((size_t)AB_ENVS, sizeof(int32_t));
        steps[k] = (int32_t *)calloc((size_t)AB_ENVS, sizeof(int32_t));
        teachers[k] = (teacher_t *)calloc((size_t)AB_ENVS, sizeof(teacher_t));
        if (tr_mt_reset_all_ex(pool[k], obs[k], critic[k], info[k]) != 0) {
            fprintf(stderr, "FAIL skip-light-ab reset_all_ex\n");
            return 1;
        }
        for (i = 0; i < AB_ENVS; i++)
            teacher_reset(&teachers[k][i], NULL, AB_FS, (ab_steps + 8) * AB_FS, 0);
    }
    for (s = 0; s < ab_steps; s++) {
        for (k = 0; k < 2; k++) {
            double t0 = pr_now_s();
            for (i = 0; i < AB_ENVS; i++)
                teacher_act(&teachers[k][i], &obs[k][i * TR_MT_PROG_OBS],
                            &info[k][i * TR_MT_INFO], 0.0f, NULL,
                            &acts[k][i * TR_MT_ACT], &acts[k][i * TR_MT_ACT]);
            for (g = 0; g < AB_GROUPS; g++) {
                int gs = tr_mt_group_start(pool[k], g);
                int ge = g + 1 < AB_GROUPS ? tr_mt_group_start(pool[k], g + 1) : AB_ENVS;
                if (tr_mt_submit_range(pool[k], g, gs, ge - gs, acts[k], NULL) != 0) {
                    fprintf(stderr, "FAIL skip-light-ab submit_range\n");
                    return 1;
                }
            }
            for (g = 0; g < AB_GROUPS; g++) {
                if (tr_mt_wait_group_ex(pool[k], g, obs[k], critic[k], info[k], done[k], err[k],
                                        steps[k]) != 0) {
                    fprintf(stderr, "FAIL skip-light-ab wait_group_ex\n");
                    return 1;
                }
            }
            wall[k] += pr_now_s() - t0;
            for (i = 0; i < AB_ENVS; i++) {
                uint32_t ms = (uint32_t)info[k][i * TR_MT_INFO + 1];
                if (err[k][i] != 0)
                    errs++;
                ms_or[k] |= ms;
                env_ms[k][i] |= ms;
            }
        }
        if (first_div < 0
            && (memcmp(obs[0], obs[1], (size_t)AB_ENVS * TR_MT_PROG_OBS * sizeof(float)) != 0
                || memcmp(critic[0], critic[1],
                          (size_t)AB_ENVS * TR_MT_PROG_CRITIC_OBS * sizeof(float)) != 0
                || memcmp(info[0], info[1], (size_t)AB_ENVS * TR_MT_INFO * sizeof(float)) != 0
                || memcmp(acts[0], acts[1], (size_t)AB_ENVS * TR_MT_ACT * sizeof(int32_t)) != 0))
            first_div = s;
    }
    for (i = 0; i < AB_ENVS; i++)
        printf("AB env=%2d scen=%d ms_light0=0x%03x ms_light1=0x%03x %s\n", i, i % n_scen,
               (unsigned)env_ms[0][i], (unsigned)env_ms[1][i],
               env_ms[0][i] == env_ms[1][i] ? "same" : "DIFF");
    for (k = 0; k < 2; k++) {
        tr_mt_destroy(pool[k]);
        free(obs[k]);
        free(critic[k]);
        free(info[k]);
        free(acts[k]);
        free(done[k]);
        free(err[k]);
        free(steps[k]);
        free(teachers[k]);
    }
    printf("%s skip-light-ab: %d envs x %d steps (frame_skip %d, liquid_radius 200, skip_dust 1, "
           "skip_dirty 1) ms_light0=0x%03x ms_light1=0x%03x first_divergence=%d errs=%d "
           "wall_s light0=%.2f light1=%.2f\n",
           (memcmp(env_ms[0], env_ms[1], sizeof(env_ms[0])) == 0 && errs == 0) ? "PASS" : "FAIL",
           AB_ENVS, ab_steps, AB_FS, (unsigned)ms_or[0], (unsigned)ms_or[1], first_div, errs,
           wall[0], wall[1]);
    return (memcmp(env_ms[0], env_ms[1], sizeof(env_ms[0])) == 0 && errs == 0) ? 0 : 1;
}

static int load_scenarios_file(const char *path, char bufs[][4096], const char *ptrs[], int max_n)
{
    FILE *f = fopen(path, "r");
    char line[4096];
    int n = 0;
    if (!f) {
        perror("fopen scenarios-file");
        return -1;
    }
    while (fgets(line, sizeof(line), f) && n < max_n) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'
                           || line[len - 1] == ' ' || line[len - 1] == '\t'))
            line[--len] = '\0';
        if (len == 0 || line[0] == '#')
            continue;
        snprintf(bufs[n], 4096, "%s", line);
        ptrs[n] = bufs[n];
        n++;
    }
    fclose(f);
    return n;
}

int main(int argc, char **argv)
{
    const char *base_scen = LUMINITE_ROOT "/out/golden/golden/scen/base-v2/scenario";
    const char *s2_scen = LUMINITE_ROOT "/out/progression-check/s2/scenario";
    const char *scen_file = NULL;
    const char *out_path = NULL;
    int self_test = 0;
    int ab_steps = 0;
    int n_envs = 16;
    int n_eps = 16;
    int max_steps = 3000;
    int stall_steps = 0;
    int frame_skip = 4;
    uint64_t seed = 1;
    float noise = 0.05f;
    int min_milestones = 0;
    int trace_env = -1;
    char scen_bufs[TR_MT_MAX_SCENARIOS][4096];
    const char *scenarios[TR_MT_MAX_SCENARIOS];
    int n_scen = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            self_test = 1;
        } else if (strcmp(argv[i], "--skip-light-ab") == 0 && i + 1 < argc) {
            ab_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--episodes") == 0 && i + 1 < argc) {
            n_eps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--envs") == 0 && i + 1 < argc) {
            n_envs = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--max-steps") == 0 && i + 1 < argc) {
            max_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--stall-steps") == 0 && i + 1 < argc) {
            stall_steps = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--frame-skip") == 0 && i + 1 < argc) {
            frame_skip = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--noise") == 0 && i + 1 < argc) {
            noise = strtof(argv[++i], NULL);
        } else if (strcmp(argv[i], "--min-milestones") == 0 && i + 1 < argc) {
            min_milestones = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--trace-env") == 0 && i + 1 < argc) {
            trace_env = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--scenarios-file") == 0 && i + 1 < argc) {
            scen_file = argv[++i];
        } else if (strcmp(argv[i], "--base") == 0 && i + 1 < argc) {
            base_scen = argv[++i];
        } else if (strcmp(argv[i], "--s2") == 0 && i + 1 < argc) {
            s2_scen = argv[++i];
        } else if (argv[i][0] != '-' && !out_path) {
            out_path = argv[i];
        }
    }

    if (scen_file) {
        n_scen = load_scenarios_file(scen_file, scen_bufs, scenarios, TR_MT_MAX_SCENARIOS);
        if (n_scen <= 0) {
            fprintf(stderr, "FAIL no scenarios in %s\n", scen_file);
            return 2;
        }
    } else {
        if (ensure_default_scenarios(base_scen, s2_scen) != 0)
            return 2;
        scenarios[0] = base_scen;
        scenarios[1] = s2_scen;
        n_scen = 2;
    }

    if (self_test)
        return run_self_test(scenarios, n_scen);
    if (ab_steps > 0)
        return run_skip_light_ab(scenarios, n_scen, ab_steps);

    if (!out_path) {
        fprintf(stderr,
                "usage: prog_record --self-test | --skip-light-ab STEPS | --out OUT.lbc "
                "[--episodes N] [--envs N] "
                "[--max-steps N] [--stall-steps N] [--frame-skip N] [--seed S] [--noise F] "
                "[--min-milestones N] [--scenarios-file FILE] [--trace-env K]\n");
        return 2;
    }
    return record_episodes(out_path, scenarios, n_scen, n_envs, n_eps, max_steps, stall_steps,
                           frame_skip,
                           seed, noise, min_milestones, trace_env);
}
