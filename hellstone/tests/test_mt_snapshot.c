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

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static int scen_exists(const char *dir)
{
    char buf[4096];
    if (!dir || !dir[0])
        return 0;
    snprintf(buf, sizeof(buf), "%s/manifest.json", dir);
    return access(buf, F_OK) == 0;
}

static const char *pick_base_v2(void)
{
    static const char *const cands[] = {
        LUMINITE_ROOT "/out/golden/golden/scen/base-v2/scenario",
        LUMINITE_ROOT "/out/cs/statelog-dev/scen/base-v2/scenario",
        "/home/infatoshi/dev/luminite/out/golden/golden/scen/base-v2/scenario",
    };
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        if (scen_exists(cands[i]))
            return cands[i];
    }
    return NULL;
}

static const char *pick_s2(void)
{
    static const char *const cands[] = {
        LUMINITE_ROOT "/out/worldbank/train/s2/scenario",
        "/home/infatoshi/dev/luminite/out/worldbank/train/s2/scenario",
    };
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        if (scen_exists(cands[i]))
            return cands[i];
    }
    return NULL;
}

static void fill_det_action(int env_mode, int step_idx, int32_t *act_out)
{
    if (env_mode == TR_MT_MODE_PROGRESSION) {
        /* Legal progression actions: move, vert, use, aim, craft */
        act_out[0] = (step_idx / 10) % 3; /* move: 0, 1, 2 */
        act_out[1] = (step_idx % 17 == 0) ? 1 : 0; /* occasional jump */
        act_out[2] = (step_idx % 3 == 0) ? 2 : 0; /* use right */
        act_out[3] = step_idx % 8; /* aim 0..7 */
        act_out[4] = (step_idx / 5) % 4; /* hotbar 0..3 */
        act_out[5] = 0; /* craft none */
    } else {
        act_out[0] = (step_idx / 8) % 3;
        act_out[1] = (step_idx % 13 == 0) ? 1 : 0;
        act_out[2] = (step_idx % 2 == 0) ? 1 : 0;
        act_out[3] = step_idx % 8;
        act_out[4] = 0;
        act_out[5] = 0;
    }
}

static int check_bit_exact_buf(const char *label, int step, const float *a, const float *b,
                               size_t n_floats)
{
    if (memcmp(a, b, n_floats * sizeof(float)) == 0)
        return 0;
    for (size_t i = 0; i < n_floats; i++) {
        uint32_t ua = 0, ub = 0;
        memcpy(&ua, &a[i], 4);
        memcpy(&ub, &b[i], 4);
        if (ua != ub) {
            fprintf(stderr, "FAIL %s step %d idx %zu: 0x%08x (%g) != 0x%08x (%g)\n",
                    label, step, i, ua, (double)a[i], ub, (double)b[i]);
            return -1;
        }
    }
    return -1;
}

static int test_capture_restore_parity(const char *scen, int env_mode, int fastpath)
{
    tr_mt_cfg_t cfg;
    tr_mt_cfg_default(&cfg);
    cfg.scenarios = &scen;
    cfg.n_scenarios = 1;
    cfg.n_envs = 2;
    cfg.n_groups = 1;
    cfg.n_threads = 2;
    cfg.frame_skip = 4;
    cfg.max_steps = 1000;
    cfg.client = 1;
    cfg.tile_updates = 0;
    cfg.arena = 1;
    cfg.player_full = 1;
    cfg.env_mode = env_mode;
    cfg.passthrough_reset = 0;
    cfg.prestage = 0;
    if (fastpath) {
        cfg.liquid_radius = 200;
        cfg.skip_dust = 1;
        cfg.skip_dirty = 1;
    } else {
        cfg.liquid_radius = 0;
        cfg.skip_dust = 0;
        cfg.skip_dirty = 0;
    }

    tr_mt_pool_t *p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL tr_mt_create (mode=%d fastpath=%d): %s\n",
                env_mode, fastpath, tr_mt_last_error());
        return 1;
    }

    int obs_dim = tr_mt_obs_dim(p);
    int crit_dim = tr_mt_critic_dim(p);
    int info_dim = tr_mt_info_dim(p);

    float *obs = (float *)calloc((size_t)(2 * obs_dim), sizeof(float));
    float *crit = (float *)calloc((size_t)(2 * (crit_dim > 0 ? crit_dim : 1)), sizeof(float));
    float *info = (float *)calloc((size_t)(2 * info_dim), sizeof(float));
    int32_t done[2] = {0, 0}, err[2] = {0, 0}, steps[2] = {0, 0};
    int32_t act[2 * TR_MT_ACT];

    if (tr_mt_reset_all_ex(p, obs, crit_dim > 0 ? crit : NULL, info) != 0) {
        fprintf(stderr, "FAIL reset_all_ex: %s\n", tr_mt_last_error());
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    /* Step env 0 and env 1 for 60 steps (240 ticks) with different actions so env 1 diverges */
    for (int s = 0; s < 60; s++) {
        fill_det_action(env_mode, s, &act[0]);
        fill_det_action(env_mode, s + 100, &act[TR_MT_ACT]);
        if (tr_mt_submit_range(p, 0, 0, 2, act, NULL) != 0
            || tr_mt_wait_group_ex(p, 0, obs, crit_dim > 0 ? crit : NULL, info, done, err, steps)
                != 0) {
            fprintf(stderr, "FAIL step %d: %s\n", s, tr_mt_last_error());
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            return 1;
        }
        if (err[0] || err[1] || done[0] || done[1]) {
            fprintf(stderr, "FAIL unexpected done/err at step %d: done=(%d,%d) err=(%d,%d)\n",
                    s, done[0], done[1], err[0], err[1]);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            return 1;
        }
    }

    if (tr_mt_env_steps(p, 0) != 60) {
        fprintf(stderr, "FAIL env 0 steps=%d != 60\n", tr_mt_env_steps(p, 0));
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    uint64_t t0 = now_ns();
    tr_mt_snap_t *snap = tr_mt_snapshot_capture(p, 0);
    double cap_ms = (double)(now_ns() - t0) * 1e-6;
    if (!snap) {
        fprintf(stderr, "FAIL snapshot_capture: %s\n", tr_mt_last_error());
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    size_t snap_bytes = tr_mt_snapshot_bytes(snap);
    uint32_t snap_ms = tr_mt_snapshot_milestones(snap);
    if (tr_mt_snapshot_img_slot(snap) != 0 || snap_ms != tr_mt_env_milestones(p, 0)) {
        fprintf(stderr, "FAIL snapshot metadata mismatch\n");
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    float *r_obs = (float *)calloc((size_t)obs_dim, sizeof(float));
    float *r_crit = (float *)calloc((size_t)(crit_dim > 0 ? crit_dim : 1), sizeof(float));
    float *r_info = (float *)calloc((size_t)info_dim, sizeof(float));

    t0 = now_ns();
    int rc = tr_mt_snapshot_restore_now(p, 1, snap, r_obs, crit_dim > 0 ? r_crit : NULL, r_info);
    double rst_ms = (double)(now_ns() - t0) * 1e-6;
    if (rc != 0) {
        fprintf(stderr, "FAIL snapshot_restore_now: %s\n", tr_mt_last_error());
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        free(r_obs);
        free(r_crit);
        free(r_info);
        return 1;
    }

    /* Check immediate post-restore state bit-exact against env 0 */
    if (check_bit_exact_buf("restore_obs", 60, tr_mt_env_obs(p, 0), r_obs, (size_t)obs_dim) != 0
        || check_bit_exact_buf("restore_info", 60, tr_mt_env_info(p, 0), r_info, (size_t)info_dim)
            != 0
        || (crit_dim > 0
            && check_bit_exact_buf("restore_crit", 60, tr_mt_env_critic_obs(p, 0), r_crit,
                                   (size_t)crit_dim)
                != 0)
        || tr_mt_env_steps(p, 1) != 60
        || tr_mt_env_milestones(p, 1) != tr_mt_env_milestones(p, 0)) {
        fprintf(stderr, "FAIL post-restore state mismatch\n");
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        free(r_obs);
        free(r_crit);
        free(r_info);
        return 1;
    }

    /* Step env 0 and env 1 with identical deterministic actions for 125 steps (500 ticks) */
    for (int s = 0; s < 125; s++) {
        fill_det_action(env_mode, 60 + s, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        if (tr_mt_submit_range(p, 0, 0, 2, act, NULL) != 0
            || tr_mt_wait_group_ex(p, 0, obs, crit_dim > 0 ? crit : NULL, info, done, err, steps)
                != 0) {
            fprintf(stderr, "FAIL rollout step %d: %s\n", s, tr_mt_last_error());
            tr_mt_snapshot_free(snap);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            free(r_obs);
            free(r_crit);
            free(r_info);
            return 1;
        }
        if (err[0] || err[1] || done[0] != done[1] || steps[0] != steps[1]
            || tr_mt_env_milestones(p, 0) != tr_mt_env_milestones(p, 1)
            || check_bit_exact_buf("obs", s, &obs[0], &obs[obs_dim], (size_t)obs_dim) != 0
            || check_bit_exact_buf("info", s, &info[0], &info[info_dim], (size_t)info_dim) != 0
            || (crit_dim > 0
                && check_bit_exact_buf("crit", s, &crit[0], &crit[crit_dim], (size_t)crit_dim)
                    != 0)) {
            fprintf(stderr, "FAIL bit-exact divergence at step %d (mode=%d fastpath=%d)\n",
                    s, env_mode, fastpath);
            tr_mt_snapshot_free(snap);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            free(r_obs);
            free(r_crit);
            free(r_info);
            return 1;
        }
    }

    printf("PASS parity mode=%d fastpath=%d snap=%.2f MB cap=%.2f ms rst=%.2f ms "
           "125steps_bitexact=OK\n",
           env_mode, fastpath, (double)snap_bytes / (1024.0 * 1024.0), cap_ms, rst_ms);

    tr_mt_snapshot_free(snap);
    tr_mt_destroy(p);
    free(obs);
    free(crit);
    free(info);
    free(r_obs);
    free(r_crit);
    free(r_info);
    return 0;
}

static int test_arm_and_refcount(const char *scen, int passthrough)
{
    tr_mt_cfg_t cfg;
    tr_mt_cfg_default(&cfg);
    cfg.scenarios = &scen;
    cfg.n_scenarios = 1;
    cfg.n_envs = 2;
    cfg.n_groups = 1;
    cfg.n_threads = 2;
    cfg.frame_skip = 4;
    cfg.max_steps = 40;
    cfg.client = 1;
    cfg.tile_updates = 0;
    cfg.arena = 1;
    cfg.player_full = 1;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;
    cfg.passthrough_reset = passthrough;
    cfg.prestage = 1;
    cfg.liquid_radius = 200;
    cfg.skip_dust = 1;
    cfg.skip_dirty = 1;

    tr_mt_pool_t *p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL arm create: %s\n", tr_mt_last_error());
        return 1;
    }

    int obs_dim = tr_mt_obs_dim(p);
    int crit_dim = tr_mt_critic_dim(p);
    int info_dim = tr_mt_info_dim(p);

    float *obs = (float *)calloc((size_t)(2 * obs_dim), sizeof(float));
    float *crit = (float *)calloc((size_t)(2 * crit_dim), sizeof(float));
    float *info = (float *)calloc((size_t)(2 * info_dim), sizeof(float));
    int32_t done[2] = {0, 0}, err[2] = {0, 0}, steps[2] = {0, 0};
    int32_t act[2 * TR_MT_ACT];

    tr_mt_reset_all_ex(p, obs, crit, info);

    /* Step env 0 to step 25 */
    for (int s = 0; s < 25; s++) {
        fill_det_action(TR_MT_MODE_PROGRESSION, s, &act[0]);
        fill_det_action(TR_MT_MODE_PROGRESSION, s + 50, &act[TR_MT_ACT]);
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
    }

    tr_mt_snap_t *snap = tr_mt_snapshot_capture(p, 0);
    if (!snap) {
        fprintf(stderr, "FAIL arm capture\n");
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    float snap_obs[TR_MT_PROG_OBS];
    float snap_crit[TR_MT_PROG_CRITIC_OBS];
    float snap_info[TR_MT_INFO];
    memcpy(snap_obs, tr_mt_env_obs(p, 0), sizeof(snap_obs));
    memcpy(snap_crit, tr_mt_env_critic_obs(p, 0), sizeof(snap_crit));
    memcpy(snap_info, tr_mt_env_info(p, 0), sizeof(snap_info));
    uint32_t snap_ms = tr_mt_snapshot_milestones(snap);

    /* Arm env 1, then immediately free caller's handle to test refcount safety */
    if (tr_mt_snapshot_arm(p, 1, snap) != 0) {
        fprintf(stderr, "FAIL arm\n");
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }
    tr_mt_snapshot_free(snap);

    /* Step until env 1 hits max_steps (40), i.e., 15 more steps (25 -> 40) */
    for (int s = 25; s < 40; s++) {
        fill_det_action(TR_MT_MODE_PROGRESSION, s + 50, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
    }

    if (done[1] != 1 || err[1] != 0) {
        fprintf(stderr, "FAIL expected done[1]==1 err[1]==0, got done=%d err=%d\n",
                done[1], err[1]);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    if (passthrough) {
        /* One more pass-through step triggers the armed reset */
        fill_det_action(TR_MT_MODE_PROGRESSION, 999, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
        if (done[1] != 0 || err[1] != 0) {
            fprintf(stderr, "FAIL passthrough reset done=%d err=%d\n", done[1], err[1]);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            return 1;
        }
    }

    /* Env 1 should now be at the armed snapshot's exact state (step 25) */
    if (tr_mt_env_steps(p, 1) != 25 || tr_mt_env_milestones(p, 1) != snap_ms
        || check_bit_exact_buf("arm_obs", 25, snap_obs, tr_mt_env_obs(p, 1), (size_t)obs_dim) != 0
        || check_bit_exact_buf("arm_crit", 25, snap_crit, tr_mt_env_critic_obs(p, 1),
                               (size_t)crit_dim)
            != 0
        || check_bit_exact_buf("arm_info", 25, snap_info, tr_mt_env_info(p, 1), (size_t)info_dim)
            != 0) {
        fprintf(stderr, "FAIL armed reset did not land on snapshot state\n");
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    /* Disarm env 1 and run to next reset -> should return to t=0. An armed
     * restore gets a full fresh horizon (max_steps = 40 steps from the
     * restore: 25 -> 65), so the episode must not end at step 40. */
    if (tr_mt_snapshot_arm(p, 1, NULL) != 0) {
        fprintf(stderr, "FAIL disarm\n");
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }
    for (int s = 25; s < 65; s++) {
        fill_det_action(TR_MT_MODE_PROGRESSION, s, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
        if (s < 64 && done[1] != 0 && err[1] == 0 && info[TR_MT_INFO + 6] == 0.0f) {
            fprintf(stderr, "FAIL armed episode ended at step %d: horizon starved\n", s + 1);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            return 1;
        }
    }
    if (passthrough) {
        fill_det_action(TR_MT_MODE_PROGRESSION, 999, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
    }
    if (tr_mt_env_steps(p, 1) != 0) {
        fprintf(stderr, "FAIL disarmed reset expected steps=0, got %d\n", tr_mt_env_steps(p, 1));
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    printf("PASS arm_and_refcount passthrough=%d\n", passthrough);
    tr_mt_destroy(p);
    free(obs);
    free(crit);
    free(info);
    return 0;
}

static int test_cross_scenario(const char *scen0, const char *scen1)
{
    const char *scens[2] = {scen0, scen1};
    tr_mt_cfg_t cfg;
    tr_mt_cfg_default(&cfg);
    cfg.scenarios = scens;
    cfg.n_scenarios = 2;
    cfg.n_envs = 2;
    cfg.n_groups = 1;
    cfg.n_threads = 2;
    cfg.frame_skip = 4;
    cfg.max_steps = 1000;
    cfg.client = 1;
    cfg.tile_updates = 0;
    cfg.arena = 1;
    cfg.player_full = 1;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;
    cfg.passthrough_reset = 0;
    cfg.prestage = 0;
    cfg.liquid_radius = 200;
    cfg.skip_dust = 1;
    cfg.skip_dirty = 1;

    tr_mt_pool_t *p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL cross-scenario create: %s\n", tr_mt_last_error());
        return 1;
    }

    if (tr_mt_env_img_slot(p, 0) != 0 || tr_mt_env_img_slot(p, 1) != 1) {
        fprintf(stderr, "FAIL initial slots (%d, %d)\n",
                tr_mt_env_img_slot(p, 0), tr_mt_env_img_slot(p, 1));
        tr_mt_destroy(p);
        return 1;
    }

    int obs_dim = tr_mt_obs_dim(p);
    int crit_dim = tr_mt_critic_dim(p);
    int info_dim = tr_mt_info_dim(p);

    float *obs = (float *)calloc((size_t)(2 * obs_dim), sizeof(float));
    float *crit = (float *)calloc((size_t)(2 * crit_dim), sizeof(float));
    float *info = (float *)calloc((size_t)(2 * info_dim), sizeof(float));
    int32_t done[2] = {0, 0}, err[2] = {0, 0}, steps[2] = {0, 0};
    int32_t act[2 * TR_MT_ACT];

    tr_mt_reset_all_ex(p, obs, crit, info);

    for (int s = 0; s < 60; s++) {
        fill_det_action(TR_MT_MODE_PROGRESSION, s, &act[0]);
        fill_det_action(TR_MT_MODE_PROGRESSION, s + 30, &act[TR_MT_ACT]);
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
    }

    /* Capture env 1 (img_slot=1, s2) and restore onto env 0 (was img_slot=0, base-v2) */
    tr_mt_snap_t *snap = tr_mt_snapshot_capture(p, 1);
    if (!snap || tr_mt_snapshot_img_slot(snap) != 1) {
        fprintf(stderr, "FAIL cross-scenario capture\n");
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    if (tr_mt_snapshot_restore_now(p, 0, snap, NULL, NULL, NULL) != 0) {
        fprintf(stderr, "FAIL cross-scenario restore: %s\n", tr_mt_last_error());
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }
    if (tr_mt_env_img_slot(p, 0) != 1) {
        fprintf(stderr, "FAIL cross-scenario img_slot=%d != 1\n", tr_mt_env_img_slot(p, 0));
        tr_mt_snapshot_free(snap);
        tr_mt_destroy(p);
        free(obs);
        free(crit);
        free(info);
        return 1;
    }

    for (int s = 0; s < 125; s++) {
        fill_det_action(TR_MT_MODE_PROGRESSION, 60 + s, &act[0]);
        memcpy(&act[TR_MT_ACT], &act[0], TR_MT_ACT * sizeof(int32_t));
        tr_mt_submit_range(p, 0, 0, 2, act, NULL);
        tr_mt_wait_group_ex(p, 0, obs, crit, info, done, err, steps);
        if (err[0] || err[1] || done[0] != done[1] || steps[0] != steps[1]
            || tr_mt_env_milestones(p, 0) != tr_mt_env_milestones(p, 1)
            || check_bit_exact_buf("cross_obs", s, &obs[0], &obs[obs_dim], (size_t)obs_dim) != 0
            || check_bit_exact_buf("cross_info", s, &info[0], &info[info_dim], (size_t)info_dim)
                != 0
            || check_bit_exact_buf("cross_crit", s, &crit[0], &crit[crit_dim], (size_t)crit_dim)
                != 0) {
            fprintf(stderr, "FAIL cross-scenario divergence at step %d\n", s);
            tr_mt_snapshot_free(snap);
            tr_mt_destroy(p);
            free(obs);
            free(crit);
            free(info);
            return 1;
        }
    }

    printf("PASS cross_scenario snap=%.2f MB 125steps_bitexact=OK\n",
           (double)tr_mt_snapshot_bytes(snap) / (1024.0 * 1024.0));
    tr_mt_snapshot_free(snap);
    tr_mt_destroy(p);
    free(obs);
    free(crit);
    free(info);
    return 0;
}

/* Idle steps of env 0 until its episode ends (stall horizon), -1 on error. */
static int stall_steps_to_done(tr_mt_pool_t *p, int limit, float *obs, float *info)
{
    int32_t act[2 * TR_MT_ACT];
    int32_t done[2] = {0, 0}, err[2] = {0, 0}, steps[2] = {0, 0};
    int n;
    memset(act, 0, sizeof(act));
    for (n = 1; n <= limit; n++) {
        if (tr_mt_step_range(p, 0, 2, act, NULL, obs, info, done, err, steps) != 0 || err[0])
            return -1;
        if (done[0])
            return n;
    }
    return 0;
}

/* stall_steps: an idle t=0 episode ends after exactly stall_steps steps, and
 * an armed Go-Explore restore of a cell captured late in its stall window
 * gets a full fresh window (not the remaining few steps). */
static int test_stall_restore(const char *scen)
{
    enum { STALL = 10, CAPTURE_AT = 6 };
    tr_mt_cfg_t cfg;
    tr_mt_cfg_default(&cfg);
    cfg.scenarios = &scen;
    cfg.n_scenarios = 1;
    cfg.n_envs = 2;
    cfg.n_groups = 1;
    cfg.n_threads = 2;
    cfg.frame_skip = 4;
    cfg.max_steps = 1000;
    cfg.stall_steps = STALL;
    cfg.client = 1;
    cfg.env_mode = TR_MT_MODE_PROGRESSION;
    cfg.passthrough_reset = 0;
    cfg.prestage = 1;
    cfg.liquid_radius = 200;
    cfg.skip_dust = 1;
    cfg.skip_dirty = 1;

    tr_mt_pool_t *p = tr_mt_create(&cfg);
    if (!p) {
        fprintf(stderr, "FAIL stall create: %s\n", tr_mt_last_error());
        return 1;
    }
    if (tr_mt_obs_dim(p) != TR_MT_PROG_OBS) {
        fprintf(stderr, "FAIL stall obs_dim %d\n", tr_mt_obs_dim(p));
        tr_mt_destroy(p);
        return 1;
    }
    float *obs = (float *)calloc((size_t)(2 * TR_MT_PROG_OBS), sizeof(float));
    float *info = (float *)calloc((size_t)(2 * TR_MT_INFO), sizeof(float));
    int fail = 0;
    tr_mt_reset_all(p, obs, info);

    int first = stall_steps_to_done(p, 100, obs, info);
    int pre = stall_steps_to_done(p, CAPTURE_AT, obs, info);
    tr_mt_snap_t *snap = pre == 0 ? tr_mt_snapshot_capture(p, 0) : NULL;
    if (snap)
        tr_mt_snapshot_arm(p, 0, snap);
    int rest = stall_steps_to_done(p, 100, obs, info);
    int restored = stall_steps_to_done(p, 100, obs, info);
    if (first != STALL || pre != 0 || !snap || rest != STALL - CAPTURE_AT || restored != STALL) {
        fprintf(stderr, "FAIL stall_restore first=%d pre=%d snap=%d rest=%d restored=%d (want %d 0 1 %d %d)\n",
                first, pre, snap != NULL, rest, restored, STALL, STALL - CAPTURE_AT, STALL);
        fail = 1;
    } else {
        printf("PASS stall_restore stall=%d t0_done_at=%d restored_window=%d (captured at step %d)\n",
               STALL, first, restored, CAPTURE_AT);
    }
    tr_mt_snapshot_free(snap);
    tr_mt_destroy(p);
    free(obs);
    free(info);
    return fail;
}

int main(int argc, char **argv)
{
    const char *base_v2 = argc > 1 ? argv[1] : pick_base_v2();
    const char *s2 = argc > 2 ? argv[2] : pick_s2();
    int fail = 0;

    if (!base_v2) {
        fprintf(stderr, "SKIP/FAIL: base-v2 scenario not found\n");
        return 1;
    }

    fail |= test_stall_restore(base_v2);
    fail |= test_capture_restore_parity(base_v2, TR_MT_MODE_COMBAT, 1);
    fail |= test_capture_restore_parity(base_v2, TR_MT_MODE_COMBAT, 0);
    fail |= test_capture_restore_parity(base_v2, TR_MT_MODE_PROGRESSION, 1);
    fail |= test_capture_restore_parity(base_v2, TR_MT_MODE_PROGRESSION, 0);
    fail |= test_arm_and_refcount(base_v2, 0);
    fail |= test_arm_and_refcount(base_v2, 1);
    if (s2) {
        fail |= test_cross_scenario(base_v2, s2);
    } else {
        fprintf(stderr, "FAIL: s2 scenario not found for cross-scenario test\n");
        fail |= 1;
    }

    if (fail == 0)
        printf("ALL SNAPSHOT TESTS PASSED\n");
    return fail;
}
