/* test_mt_boss: env_mode 2 (TR_MT_MODE_BOSS, boss_env.h) through
 * libhellstone_env.so on the procedural boss banks.
 *
 * Per bank (King Slime, Eye of Cthulhu holdout lists; eval_mode 1, so
 * boss_hp_pct 100): 4 envs, 200 steps, frame_skip 2, arena 0, client 1.
 *   env 0, 1: Minishark (hotbar 0), aim the 16-direction compass at the boss
 *             from info[2,3] / info[7,8], fire, walk toward it.
 *   env 2:    same, plus QuickHeal every 7th step.
 *   env 3:    QuickGrapple aimed straight up every 9th step, idle otherwise.
 * Checks: dims 415 / 32 / 6, every env's first obs, critic obs non-zero and
 * finite, the boss spawned (info[11] > 0), zero err over every step,
 * boss damage dealt by the aiming envs (info[12] > 0), at least one
 * grapple launched (info[19]). Then the eval guard: eval_mode 1 with
 * boss_hp_pct 50 must be refused (tr_mt_create returns NULL).
 *
 * Usage: test_mt_boss [king_slime] [eoc]   (default: both; holdout.txt under
 * LUMINITE_ROOT/out/bossbank, else ~/dev/luminite/out/bossbank). */
#define _POSIX_C_SOURCE 200809L

#include "terraria/mt_env.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

#ifndef TR_MT_HAS_BOSS
#error "mt_env.h lacks TR_MT_HAS_BOSS"
#endif

enum { N_ENVS = 4, N_STEPS = 200, FRAME_SKIP = 2 };

#define I_DEAD 6
#define I_BOSS_X 7
#define I_BOSS_Y 8
#define I_KILL 10
#define I_HP_FRAC 11
#define I_DMG 12
#define I_ERR 13
#define I_GRAPPLE 19
#define I_HEAL 20
#define I_OUTCOME 22

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

/* Reads up to cap scenario paths (one per line) from list. */
static int read_list(const char *list, char paths[][1024], int cap)
{
    FILE *f = fopen(list, "r");
    int n = 0;
    if (!f)
        return -1;
    while (n < cap && fgets(paths[n], 1024, f)) {
        size_t l = strlen(paths[n]);
        while (l > 0 && (paths[n][l - 1] == '\n' || paths[n][l - 1] == '\r'))
            paths[n][--l] = 0;
        if (l > 0)
            n++;
    }
    fclose(f);
    return n;
}

static int pick_bank(const char *name, char *out, size_t cap)
{
    const char *roots[] = {LUMINITE_ROOT "/out/bossbank", "/home/infatoshi/dev/luminite/out/bossbank"};
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
        snprintf(out, cap, "%s/%s/holdout.txt", roots[i], name);
        if (access(out, R_OK) == 0)
            return 0;
    }
    return -1;
}

static int aim_dir(float dx, float dy)
{
    double a = atan2((double)dy, (double)dx);
    int d = (int)lround(a / (3.14159265358979323846 / 8.0));
    return ((d % 16) + 16) % 16;
}

static int vec_check(const char *label, int env, const float *v, int n)
{
    int nz = 0;
    for (int k = 0; k < n; k++) {
        if (!isfinite(v[k])) {
            fprintf(stderr, "FAIL %s env %d: non-finite at %d\n", label, env, k);
            return -1;
        }
        nz += v[k] != 0.0f;
    }
    if (nz == 0) {
        fprintf(stderr, "FAIL %s env %d: all zero\n", label, env);
        return -1;
    }
    return nz;
}

static void base_cfg(tr_mt_cfg_t *c, const char *const *scens, int n_scen, int32_t boss_type)
{
    tr_mt_cfg_default(c);
    c->scenarios = scens;
    c->n_scenarios = n_scen;
    c->n_envs = N_ENVS;
    c->n_groups = 1;
    c->frame_skip = FRAME_SKIP;
    c->max_steps = N_STEPS;
    c->arena = 0;
    c->client = 1;
    c->tile_updates = 0;
    c->player_full = 1;
    c->eval_mode = 1; /* holdout banks */
    c->env_mode = TR_MT_MODE_BOSS;
    c->boss_type = boss_type;
    c->boss_hp_pct = 100;
}

static int run_bank(const char *name, int32_t boss_type)
{
    static char paths[TR_MT_MAX_SCENARIOS][1024];
    const char *scens[TR_MT_MAX_SCENARIOS];
    char list[1024];
    tr_mt_cfg_t c;
    tr_mt_pool_t *p;
    float *obs, *crit, *info;
    int32_t act[N_ENVS * TR_MT_ACT];
    int32_t done[N_ENVS], err[N_ENVS], steps[N_ENVS];
    float max_dmg[N_ENVS] = {0}, max_grapple = 0.0f, max_heal = 0.0f, min_hp = 1.0f;
    int n_done = 0, n_dead = 0, n_kill = 0, n_err = 0, fails = 0;
    int n, odim, cdim;
    uint64_t t0;
    double secs;

    if (pick_bank(name, list, sizeof(list)) != 0) {
        fprintf(stderr, "FAIL %s: no holdout.txt bank found\n", name);
        return 1;
    }
    n = read_list(list, paths, TR_MT_MAX_SCENARIOS);
    if (n <= 0) {
        fprintf(stderr, "FAIL %s: empty bank %s\n", name, list);
        return 1;
    }
    for (int i = 0; i < n; i++)
        scens[i] = paths[i];
    base_cfg(&c, scens, n, boss_type);
    t0 = now_ns();
    p = tr_mt_create(&c);
    if (!p) {
        fprintf(stderr, "FAIL %s create: %s\n", name, tr_mt_last_error());
        return 1;
    }
    printf("%s: %d scenarios from %s, create %.2f s\n", name, n, list,
           (double)(now_ns() - t0) * 1e-9);
    odim = tr_mt_obs_dim(p);
    cdim = tr_mt_critic_dim(p);
    if (odim != 415 || cdim != 32 || tr_mt_act_dim(p) != 6 || tr_mt_info_dim(p) != TR_MT_INFO) {
        fprintf(stderr, "FAIL %s dims obs %d critic %d act %d info %d\n", name, odim, cdim,
                tr_mt_act_dim(p), tr_mt_info_dim(p));
        tr_mt_destroy(p);
        return 1;
    }
    obs = calloc((size_t)N_ENVS * (size_t)odim, sizeof(float));
    crit = calloc((size_t)N_ENVS * (size_t)cdim, sizeof(float));
    info = calloc((size_t)N_ENVS * TR_MT_INFO, sizeof(float));
    if (!obs || !crit || !info || tr_mt_reset_all_ex(p, obs, crit, info) != 0) {
        fprintf(stderr, "FAIL %s reset_all_ex: %s\n", name, tr_mt_last_error());
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }
    for (int i = 0; i < N_ENVS; i++) {
        const float *in = info + (size_t)i * TR_MT_INFO;
        int a = vec_check("actor obs", i, obs + (size_t)i * (size_t)odim, odim);
        int b = vec_check("critic obs", i, crit + (size_t)i * (size_t)cdim, cdim);
        if (a < 0 || b < 0)
            fails++;
        if (!(in[I_HP_FRAC] > 0.0f)) {
            fprintf(stderr, "FAIL %s env %d: boss not spawned (hp_frac %.3f)\n", name, i,
                    (double)in[I_HP_FRAC]);
            fails++;
        }
        printf("  env %d start: player (%.1f, %.1f) boss (%.1f, %.1f) hp_frac %.3f "
               "actor nz %d critic nz %d\n",
               i, (double)in[2], (double)in[3], (double)in[I_BOSS_X], (double)in[I_BOSS_Y],
               (double)in[I_HP_FRAC], a, b);
    }

    t0 = now_ns();
    for (int s = 0; s < N_STEPS; s++) {
        for (int i = 0; i < N_ENVS; i++) {
            const float *in = info + (size_t)i * TR_MT_INFO;
            int32_t *a = act + (size_t)i * TR_MT_ACT;
            float dx = in[I_BOSS_X] - in[2];
            float dy = in[I_BOSS_Y] - in[3];
            memset(a, 0, TR_MT_ACT * sizeof(int32_t));
            if (i < 3) {
                int have_boss = in[I_HP_FRAC] > 0.0f;
                a[0] = !have_boss || fabsf(dx) < 6.0f ? 0 : (dx < 0.0f ? 1 : 2);
                a[1] = (s % 23 == 0) ? 1 : 0;
                a[2] = 1;
                a[3] = have_boss ? aim_dir(dx, dy) : 0;
                a[4] = 0;
                a[5] = (i == 2 && s % 7 == 3) ? 1 : 0;
            } else {
                a[3] = 12; /* straight up */
                a[5] = (s % 9 == 0) ? 2 : 0;
            }
        }
        if (tr_mt_submit_range(p, 0, 0, N_ENVS, act, NULL) != 0
            || tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps) != 0) {
            fprintf(stderr, "FAIL %s step %d: %s\n", name, s, tr_mt_last_error());
            fails++;
            break;
        }
        for (int i = 0; i < N_ENVS; i++) {
            const float *in = info + (size_t)i * TR_MT_INFO;
            if (err[i] != 0 || in[I_ERR] != 0.0f) {
                n_err++;
                fprintf(stderr, "FAIL %s step %d env %d: err %d\n", name, s, i, err[i]);
            }
            for (int k = 0; k < TR_MT_INFO; k++) {
                if (!isfinite(in[k])) {
                    fprintf(stderr, "FAIL %s step %d env %d: info[%d] non-finite\n", name, s, i, k);
                    fails++;
                }
            }
            if (in[I_DMG] > max_dmg[i])
                max_dmg[i] = in[I_DMG];
            if (in[I_GRAPPLE] > max_grapple)
                max_grapple = in[I_GRAPPLE];
            if (in[I_HEAL] > max_heal)
                max_heal = in[I_HEAL];
            if (in[I_HP_FRAC] > 0.0f && in[I_HP_FRAC] < min_hp)
                min_hp = in[I_HP_FRAC];
            if (done[i]) {
                n_done++;
                n_dead += in[I_DEAD] > 0.0f;
                n_kill += in[I_KILL] > 0.0f;
                printf("  env %d done at step %d: outcome %d dead %d kill %d dmg %.0f "
                       "hp_frac %.3f grapples %.0f heals %.0f\n",
                       i, steps[i], (int)in[I_OUTCOME], (int)in[I_DEAD], (int)in[I_KILL],
                       (double)in[I_DMG], (double)in[I_HP_FRAC], (double)in[I_GRAPPLE],
                       (double)in[I_HEAL]);
            }
        }
        for (int i = 0; i < N_ENVS; i++) {
            if (vec_check("actor obs", i, obs + (size_t)i * (size_t)odim, odim) < 0
                || vec_check("critic obs", i, crit + (size_t)i * (size_t)cdim, cdim) < 0)
                fails++;
        }
    }
    secs = (double)(now_ns() - t0) * 1e-9;
    if (n_err)
        fails++;
    if (!(max_dmg[0] > 0.0f || max_dmg[1] > 0.0f || max_dmg[2] > 0.0f)) {
        fprintf(stderr, "FAIL %s: no boss damage from the aiming envs\n", name);
        fails++;
    }
    if (!(max_grapple > 0.0f)) {
        fprintf(stderr, "FAIL %s: no grapple launched\n", name);
        fails++;
    }
    printf("%s %s: %d steps x %d envs in %.2f s (%.0f env steps/s, 1 caller thread pool), "
           "errors %d, done %d (dead %d kill %d), max dmg %.0f/%.0f/%.0f/%.0f, min hp_frac %.3f, "
           "grapples %.0f, heals %.0f\n",
           fails ? "FAIL" : "PASS", name, N_STEPS, N_ENVS, secs,
           (double)(N_STEPS * N_ENVS) / secs, n_err, n_done, n_dead, n_kill, (double)max_dmg[0],
           (double)max_dmg[1], (double)max_dmg[2], (double)max_dmg[3], (double)min_hp,
           (double)max_grapple, (double)max_heal);
    tr_mt_destroy(p);
    free(obs);
    free(crit);
    free(info);
    return fails ? 1 : 0;
}

static int run_eval_guard(void)
{
    static char paths[TR_MT_MAX_SCENARIOS][1024];
    const char *scens[1];
    char list[1024];
    tr_mt_cfg_t c;
    tr_mt_pool_t *p;
    if (pick_bank("king_slime", list, sizeof(list)) != 0 || read_list(list, paths, 1) != 1) {
        fprintf(stderr, "FAIL eval guard: no bank\n");
        return 1;
    }
    scens[0] = paths[0];
    base_cfg(&c, scens, 1, 50);
    c.boss_hp_pct = 50;
    p = tr_mt_create(&c);
    if (p) {
        fprintf(stderr, "FAIL eval guard: eval_mode 1 accepted boss_hp_pct 50\n");
        tr_mt_destroy(p);
        return 1;
    }
    if (!strstr(tr_mt_last_error(), "boss_hp_pct")) {
        fprintf(stderr, "FAIL eval guard: unexpected error '%s'\n", tr_mt_last_error());
        return 1;
    }
    printf("PASS eval guard: eval_mode 1 boss_hp_pct 50 refused (%s)\n", tr_mt_last_error());
    return 0;
}

int main(int argc, char **argv)
{
    int fails = 0;
    int want_ks = argc < 2, want_eoc = argc < 2;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "king_slime") == 0)
            want_ks = 1;
        else if (strcmp(argv[i], "eoc") == 0)
            want_eoc = 1;
        else {
            fprintf(stderr, "usage: %s [king_slime] [eoc]\n", argv[0]);
            return 2;
        }
    }
    fails += run_eval_guard();
    if (want_ks)
        fails += run_bank("king_slime", 50);
    if (want_eoc)
        fails += run_bank("eoc", 4);
    printf("%s test_mt_boss (%d failing checks groups)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
