/*
 * boss_record: legal Boss Gauntlet behaviour-cloning recorder (LBC1 .lbc).
 *
 *   boss_record --boss ks|eoc|qb|wof --scenarios-file LIST --out FILE.lbc
 *               [--episodes-per-world 4] [--eps-jitter 0.08] [--max-steps 2400]
 *               [--frame-skip 2] [--min-dmg 500] [--keep-only-kills 0|1|2]
 *               [--jobs N] [--seed S] [--skip-light 1] [--skip-dust 1]
 *               [--skip-dirty 1] [--liquid-radius 200] [--qb-tactics 3]
 *               [--client 1]
 *   boss_record --verify FILE.lbc
 *   boss_record --self-test [--scenarios-file LIST]
 *
 * Each episode is one fork of the loaded world and replays exactly what an
 * env_mode 2 (TR_MT_MODE_BOSS) env of libhellstone_env.so does
 * (src/tick/mt_env.c mt_episode_start / mt_episode_step): the boss-mode
 * image setup (tr_boss_setup_ex with TR_BOSS_F_NO_SPAWN), main_rand seeded
 * per episode, tr_boss_setup_ex spawning the boss on tick 0 at full life,
 * then per env step the 6-head action held for frame_skip ticks through
 * tr_boss_step / tr_boss_reward and the 415-float actor observation. The
 * RL fast-path knobs default to puffer6-luminite config/luminite_boss.ini
 * (skip_dust, skip_dirty, skip_light 1, liquid_radius 200, frame_skip 2)
 * except client: the default is the client frame (client 1, as
 * tests/test_mt_boss.c), because on the dedicated-server tick (client 0)
 * the player's Minishark bullets spawn but never damage the boss (the same
 * bot deals 0 HP in 400 steps on 8 King Slime worlds, ~330 with client 1).
 *
 * The teacher is the scripted kite of tests/boss_smoke.c (stand-off, lead
 * aim on the 16-direction compass, minions first, forecast jump dodge,
 * QuickHeal), decided once per env step from sim state. It only ever emits
 * the legal 6-head action space. --eps-jitter p perturbs the EXECUTED move,
 * jump or aim head with probability p per step (DART-style noise
 * injection); the recorded label is always the clean teacher action, so the
 * dataset carries recovery states labelled with the expert's response.
 *
 * Kept episodes: no tick error and (kill or dmg_dealt >= --min-dmg); with
 * --keep-only-kills 1 only kills; 2 kills topped up with the highest-damage
 * non-kills (dmg >= --min-dmg) while kills are under half the episodes
 * (the Queen Bee fallback). Scenario paths naming holdout banks are refused.
 *
 * LBC1 layout (puffer6-luminite src/bc.cu): 64-byte header {"LBC1", version
 * 1, num_eps, obs_dim 415, num_atns 6, act_sizes {3,3,2,16,4,3,0,0},
 * reserved, total_frames}, int64 offsets[num_eps + 1], float32
 * obs[frames][415], uint8 act[frames][6].
 */
#define _GNU_SOURCE

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "terraria/boss_env.h"
#include "terraria/checkpoint.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

#define BR_ARENA ((size_t)3 * 1024 * 1024 * 1024)
#define BR_PI 3.14159265358979323846
#define BR_MAX_WORLDS 256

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

static const uint32_t k_act_sizes[8] = {3, 3, 2, 16, 4, 3, 0, 0};

/* Per-episode record written by a job (tmp file): this header, then
 * len x TR_BOSS_OBS floats, then len x TR_BOSS_ACT uint8 labels. */
typedef struct {
    int32_t world, ep, len, outcome, err, dmg, taken, heals, grapples, minions, ticks, jittered;
    float reward;
} br_ep_t;

typedef struct {
    const char *boss_name;
    int32_t boss_type;
    char **scen;
    int n_scen;
    const char *out;
    int eps_per_world;
    float jitter;
    int max_steps;
    int frame_skip;
    int min_dmg;
    int only_kills;
    int jobs;
    uint64_t seed;
    int skip_light, skip_dust, skip_dirty, liquid_radius;
    int qb_tactics;
    int client;
    int quiet;
} br_cfg_t;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static uint64_t br_mix(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static uint64_t br_next(uint64_t *s)
{
    *s = br_mix(*s);
    return *s;
}

static float br_f01(uint64_t *s)
{
    return (float)(br_next(s) >> 40) * (1.0f / 16777216.0f);
}

/* ---- teacher (tests/boss_smoke.c scripted kite) --------------------- */

typedef struct {
    float home_x;
    int strafe_dir;
    int prev_jump;
    int stuck;
    int healed;
    int strafe;
    int minion_tiles;
    int grapple_cd;
    int dash_jump;
} br_bot_t;

static float px_c(const tr_tick_player_t *p) { return p->position.x + (float)p->width * 0.5f; }
static float py_c(const tr_tick_player_t *p) { return p->position.y + (float)p->height * 0.5f; }

static int32_t br_dir(float dx, float dy)
{
    double a = atan2((double)dy, (double)dx);
    int32_t d = (int32_t)lround(a / (BR_PI / 8.0));
    return ((d % 16) + 16) % 16;
}

/* boss_smoke.c sm_threat: a hostile NPC or projectile on a course to touch
 * the player within 14 ticks (26 for boss parts), 12 px margin. */
static int br_threat(const tr_tick_sim_t *sim, int32_t boss_type)
{
    const tr_tick_player_t *p = &sim->players[0];
    int32_t i, t;
    for (i = 0; i < sim->npc_count + sim->projectile_count; i++) {
        float x, y, w, h, vx, vy;
        int32_t horizon = 14;
        if (i < sim->npc_count) {
            const tr_tick_npc_t *q;
            if (i >= TR_TICK_SIM_NPC_CAP)
                continue;
            q = &sim->npcs[i];
            if (!q->active || q->friendly || q->town_npc || q->damage <= 0)
                continue;
            if (boss_type == TR_BOSS_WOF && tr_boss_is_part(boss_type, q->type))
                continue;
            if (tr_boss_is_part(boss_type, q->type))
                horizon = 26;
            x = q->position.x; y = q->position.y; w = (float)q->width; h = (float)q->height;
            vx = q->velocity.x; vy = q->velocity.y;
        } else {
            const tr_tick_projectile_t *q;
            int32_t j = i - sim->npc_count;
            if (j >= TR_TICK_SIM_PROJECTILE_CAP)
                break;
            q = &sim->projectiles[j];
            if (!q->active || !q->hostile)
                continue;
            x = q->position.x; y = q->position.y; w = (float)q->width; h = (float)q->height;
            vx = q->velocity.x; vy = q->velocity.y;
        }
        for (t = 0; t <= horizon; t += 2) {
            float qx = x + vx * (float)t, qy = y + vy * (float)t;
            float ppx = p->position.x + p->velocity.x * (float)t;
            float ppy = p->position.y;
            if (qx < ppx + (float)p->width + 12.0f && qx + w > ppx - 12.0f
                && qy < ppy + (float)p->height + 12.0f && qy + h > ppy - 12.0f)
                return 1;
        }
    }
    return 0;
}

static int32_t br_near_minion(const tr_tick_sim_t *sim, int32_t boss_type, float range)
{
    const tr_tick_player_t *p = &sim->players[0];
    int32_t i, best = -1;
    float bd = range;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        float d;
        if (!q->active || q->friendly || q->town_npc || q->life_max <= 1
            || tr_boss_is_part(boss_type, q->type) || q->dont_take_damage)
            continue;
        d = hypotf(q->position.x + (float)q->width * 0.5f - px_c(p),
                   q->position.y + (float)q->height * 0.5f - py_c(p));
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

static void br_bot_reset(br_bot_t *b, const tr_tick_sim_t *sim, int32_t boss_type)
{
    memset(b, 0, sizeof(*b));
    b->home_x = px_c(&sim->players[0]);
    b->strafe_dir = TR_BOSS_MOVE_RIGHT;
    b->strafe = boss_type == TR_BOSS_QUEEN_BEE ? 28 : 0;
    b->minion_tiles = boss_type == TR_BOSS_QUEEN_BEE ? 6 : 12;
    /* Jump lead before the Queen Bee dash contact: 22 ticks killed 43/60
     * train episodes at 4000 steps (8: 2/60, 16: 36/60, 26: 41/60). */
    b->dash_jump = 22;
}

static void br_bot_act(br_bot_t *b, const tr_tick_sim_t *sim, int32_t boss_type, int qb_tactics,
                       int32_t act[TR_BOSS_ACT])
{
    const tr_tick_player_t *p = &sim->players[0];
    int32_t main = tr_boss_main_slot(sim, boss_type);
    int potions = 0, k, qb_dash = 0; /* 1: jump the dash now, 2: dash, wait */

    act[0] = 0; act[1] = 0; act[2] = TR_BOSS_USE_LEFT; act[3] = 0; act[4] = 0; act[5] = 0;
    for (k = 0; k < 58; k++)
        if (p->inventory[k].potion && p->inventory[k].heal_life > 0)
            potions += p->inventory[k].stack;
    if (main >= 0) {
        const tr_tick_npc_t *bn = &sim->npcs[main];
        float bx = bn->position.x + (float)bn->width * 0.5f;
        float by = bn->position.y + (float)bn->height * 0.5f;
        float dx = bx - px_c(p), dy = by - py_c(p);
        float want = boss_type == TR_BOSS_WOF ? 40.0f * 16.0f
                   : boss_type == TR_BOSS_KING_SLIME ? 16.0f * 16.0f : 20.0f * 16.0f;
        float adx = fabsf(dx);
        if (boss_type == TR_BOSS_WOF) {
            dy = 0.0f;
            act[0] = adx < want ? (dx > 0 ? TR_BOSS_MOVE_LEFT : TR_BOSS_MOVE_RIGHT) : 0;
        } else if (adx < want)
            act[0] = dx > 0 ? TR_BOSS_MOVE_LEFT : TR_BOSS_MOVE_RIGHT;
        else if (adx > want + 14.0f * 16.0f)
            act[0] = dx > 0 ? TR_BOSS_MOVE_RIGHT : TR_BOSS_MOVE_LEFT;
        if (boss_type != TR_BOSS_WOF) {
            float off = px_c(p) - b->home_x;
            if (b->strafe) {
                if (off < -(float)b->strafe * 16.0f)
                    b->strafe_dir = TR_BOSS_MOVE_RIGHT;
                else if (off > (float)b->strafe * 16.0f)
                    b->strafe_dir = TR_BOSS_MOVE_LEFT;
                act[0] = b->strafe_dir;
            }
            if (off < -28.0f * 16.0f && act[0] == TR_BOSS_MOVE_LEFT)
                act[0] = TR_BOSS_MOVE_RIGHT;
            else if (off > 28.0f * 16.0f && act[0] == TR_BOSS_MOVE_RIGHT)
                act[0] = TR_BOSS_MOVE_LEFT;
        }
        {
            float tf = hypotf(dx, dy) / 12.0f;
            if (tf > 40.0f)
                tf = 40.0f;
            act[3] = br_dir(dx + bn->velocity.x * tf,
                            boss_type == TR_BOSS_WOF ? 0.0f : dy + bn->velocity.y * tf);
        }
        {
            int32_t mi = br_near_minion(sim, boss_type, (float)b->minion_tiles * 16.0f);
            if (mi >= 0) {
                const tr_tick_npc_t *m = &sim->npcs[mi];
                act[3] = br_dir(m->position.x + (float)m->width * 0.5f - px_c(p),
                                m->position.y + (float)m->height * 0.5f - py_c(p));
            }
        }
        if (qb_tactics && boss_type == TR_BOSS_QUEEN_BEE) {
            /* Queen Bee charge (aiStyle 43 ai[0] == 0, NPC.cs 21398-21569;
             * src/npc/ai_style_043.c): she lines up level with the player,
             * then dashes straight at them (12 px/tick normal mode). Her
             * contact was 63% of the HP the boss_smoke kite lost.
             * --qb-tactics bit 1: QuickGrapple straight up to the platform
             * tier when the dash is inside 22 tiles. Bit 2: a timed jump,
             * leaving the ground dash_jump ticks before contact instead of
             * the generic 26-tick forecast (which lands back in the dash
             * line). 3 (default) killed 43/60 train episodes vs 2/30 for
             * the plain kite (0). */
            int charging = bn->ai[0] == 0.0f && fabsf(bn->velocity.x) > 8.0f
                && (dx > 0.0f) == (bn->velocity.x < 0.0f);
            int level = fabsf(dy) < 5.0f * 16.0f;
            if (b->grapple_cd > 0)
                b->grapple_cd--;
            if ((qb_tactics & 1) && charging && level && adx < 22.0f * 16.0f
                && b->grapple_cd == 0 && p->grap_count == 0) {
                act[3] = 12; /* straight up */
                act[5] = TR_BOSS_UTIL_QUICKGRAPPLE;
                b->grapple_cd = 20;
            }
            if ((qb_tactics & 2) && charging) {
                float vc = fabsf(bn->velocity.x - p->velocity.x);
                float gap = adx - ((float)bn->width + (float)p->width) * 0.5f;
                float tc = vc > 0.5f ? gap / vc : 1e9f;
                qb_dash = tc <= (float)b->dash_jump ? 1 : 2;
            }
        }
    }
    if (qb_dash == 1) {
        /* Timed jump over the dash: leave the ground dash_jump ticks before
         * contact, fresh press (Cloud double jump) once falling. */
        if (p->velocity.y == 0.0f || (!b->prev_jump && p->velocity.y > 0.0f))
            act[1] = TR_BOSS_VERT_JUMP;
        else if (p->velocity.y < 0.0f)
            act[1] = TR_BOSS_VERT_JUMP; /* hold for full jump height */
    } else if (qb_dash == 0 && br_threat(sim, boss_type)
        && (p->velocity.y == 0.0f || (!b->prev_jump && p->velocity.y > 0.0f)))
        act[1] = TR_BOSS_VERT_JUMP;
    if (act[0] && fabsf(p->velocity.x) < 0.5f)
        b->stuck++;
    else
        b->stuck = 0;
    if (b->stuck > 2)
        act[1] = (b->stuck % 16) < 8 ? TR_BOSS_VERT_JUMP : TR_BOSS_VERT_NONE;
    if (act[5] == 0 && p->potion_delay == 0 && potions > 0
        && ((!b->healed && p->stat_life <= p->stat_life_max2 - 50)
            || p->stat_life * 2 < p->stat_life_max2)) {
        act[5] = TR_BOSS_UTIL_QUICKHEAL;
        b->healed = 1;
    }
    b->prev_jump = act[1] == TR_BOSS_VERT_JUMP;
}

/* ---- one episode (forked job) --------------------------------------- */

static int br_load(const br_cfg_t *c, const char *scen, tr_tick_sim_t *sim, tr_tick_checkpoint_t *ck,
                   tr_ck_arena_t *arena, void *mem)
{
    char err[512];
    tr_boss_state_t st_tmp;
    int rc;
    tr_ck_arena_init(arena, mem, BR_ARENA);
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    sim->rl_skip_light = c->skip_light ? 1 : 0;
    sim->pool_arena = arena;
    err[0] = 0;
    rc = tr_tick_checkpoint_load(scen, arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load %s rc=%d %s\n", scen, rc, err);
        return -1;
    }
    if (tr_tick_sim_load(sim, ck) != TR_TICK_OK || sim->player_count < 1
        || !sim->players[0].active) {
        fprintf(stderr, "FAIL sim_load %s %s\n", scen, sim->err);
        return -1;
    }
    /* mt_env image build (mt_env.c: boss mode, TR_BOSS_F_NO_SPAWN). */
    if (tr_boss_setup_ex(sim, ck, &st_tmp, c->boss_type, 100, c->max_steps * c->frame_skip,
                         TR_BOSS_F_NO_SPAWN | (c->client ? 0u : TR_BOSS_F_NO_CLIENT)) != TR_TICK_OK) {
        fprintf(stderr, "FAIL image setup %s %s\n", scen, sim->err);
        return -1;
    }
    return 0;
}

static int br_run_episode(const br_cfg_t *c, int world, int ep, const char *tmp_path)
{
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    void *mem = malloc(BR_ARENA);
    tr_tick_checkpoint_t ck;
    tr_ck_arena_t arena;
    tr_boss_state_t st;
    br_bot_t bot;
    br_ep_t rec;
    float *obs;
    uint8_t *lab;
    uint64_t uw = (uint64_t)(uint32_t)world, ue = (uint64_t)(uint32_t)ep;
    uint64_t rng = br_mix(c->seed * (uint64_t)1000003u + uw * (uint64_t)977u + ue);
    int32_t seed = (int32_t)(br_next(&rng) & 0x7fffffffu);
    FILE *f;
    int step;

    if (!sim || !mem)
        return 1;
    if (br_load(c, c->scen[world], sim, &ck, &arena, mem) != 0)
        return 1;
    /* mt_episode_start (mt_env.c) for TR_MT_MODE_BOSS. */
    sim->rl_liquid_radius = c->liquid_radius;
    sim->rl_skip_dust = c->skip_dust ? 1 : 0;
    sim->rl_skip_dirty = c->skip_dirty ? 1 : 0;
    sim->rl_skip_light = c->skip_light ? 1 : 0;
    if (sim->ck)
        sim->ck->skip_dirty = sim->rl_skip_dirty ? 1 : 0;
    if (seed == 0)
        seed = 1;
    tr_rng_stream_seed(&sim->main_rand, seed);
    if (tr_boss_setup_ex(sim, sim->ck, &st, c->boss_type, 100, c->max_steps * c->frame_skip,
                         c->client ? 0u : TR_BOSS_F_NO_CLIENT) != TR_TICK_OK) {
        fprintf(stderr, "FAIL episode setup %s %s\n", c->scen[world], sim->err);
        return 1;
    }
    obs = (float *)malloc((size_t)c->max_steps * TR_BOSS_OBS * sizeof(float));
    lab = (uint8_t *)malloc((size_t)c->max_steps * TR_BOSS_ACT);
    if (!obs || !lab)
        return 1;
    memset(&rec, 0, sizeof(rec));
    rec.world = world;
    rec.ep = ep;
    br_bot_reset(&bot, sim, c->boss_type);
    tr_boss_observe_actor(sim, &st, obs);
    for (step = 0; step < c->max_steps; step++) {
        int32_t act[TR_BOSS_ACT], exec[TR_BOSS_ACT];
        int k, h, done = 0;
        br_bot_act(&bot, sim, c->boss_type, c->qb_tactics, act);
        for (h = 0; h < TR_BOSS_ACT; h++)
            lab[(size_t)step * TR_BOSS_ACT + (size_t)h] = (uint8_t)act[h];
        memcpy(exec, act, sizeof(exec));
        if (c->jitter > 0.0f && br_f01(&rng) < c->jitter) {
            uint32_t which = (uint32_t)(br_next(&rng) % 3u);
            if (which == 0)
                exec[0] = (int32_t)(br_next(&rng) % 3u);
            else if (which == 1)
                exec[1] = exec[1] == TR_BOSS_VERT_JUMP ? TR_BOSS_VERT_NONE : TR_BOSS_VERT_JUMP;
            else
                exec[3] = (exec[3] + 16 + (int32_t)(br_next(&rng) % 5u) - 2) % 16;
            rec.jittered++;
        }
        /* mt_episode_step (mt_env.c) for TR_MT_MODE_BOSS. */
        for (k = 0; k < c->frame_skip; k++) {
            int rc = tr_boss_step(sim, &st, exec);
            if (rc != TR_TICK_OK) {
                rec.err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                if (!c->quiet)
                    fprintf(stderr, "ERR world=%d ep=%d tick=%d rc=%d %s\n", world, ep,
                            (int)st.ticks, rc, sim->err);
                done = 1;
                break;
            }
            rec.reward += tr_boss_reward(sim, &st);
            if (sim->players[0].dead || st.outcome != TR_BOSS_RUNNING) {
                done = 1;
                break;
            }
        }
        rec.len = step + 1;
        if (done || step + 1 >= c->max_steps)
            break;
        tr_boss_observe_actor(sim, &st, obs + (size_t)(step + 1) * TR_BOSS_OBS);
    }
    rec.outcome = st.outcome == TR_BOSS_RUNNING ? TR_BOSS_OUT_TIMEOUT : st.outcome;
    rec.dmg = st.dmg_dealt;
    rec.taken = st.dmg_taken;
    rec.heals = st.heals;
    rec.grapples = st.grapples;
    rec.minions = st.minion_kills;
    rec.ticks = st.ticks;
    f = fopen(tmp_path, "wb");
    if (!f)
        return 1;
    if (fwrite(&rec, sizeof(rec), 1, f) != 1
        || fwrite(obs, sizeof(float), (size_t)rec.len * TR_BOSS_OBS, f) != (size_t)rec.len * TR_BOSS_OBS
        || fwrite(lab, 1, (size_t)rec.len * TR_BOSS_ACT, f) != (size_t)rec.len * TR_BOSS_ACT) {
        fclose(f);
        return 1;
    }
    return fclose(f) == 0 ? 0 : 1;
}

/* ---- .lbc verify ----------------------------------------------------- */

static int br_verify(const char *path, int quiet)
{
    FILE *f = fopen(path, "rb");
    lbc_header_t hdr;
    int64_t *offs = NULL;
    float *buf = NULL;
    uint8_t *acts = NULL;
    struct stat stt;
    uint64_t want, i, nonfinite = 0, badact = 0;
    uint64_t hist[TR_BOSS_ACT][16];
    int h, rc = 1;

    memset(hist, 0, sizeof(hist));
    if (!f) {
        fprintf(stderr, "FAIL verify open %s\n", path);
        return 1;
    }
    if (fread(&hdr, sizeof(hdr), 1, f) != 1 || memcmp(hdr.magic, "LBC1", 4) != 0
        || hdr.version != 1 || hdr.obs_dim != TR_BOSS_OBS || hdr.num_atns != TR_BOSS_ACT
        || hdr.num_eps == 0 || hdr.total_frames == 0) {
        fprintf(stderr, "FAIL verify header %s\n", path);
        goto out;
    }
    for (h = 0; h < 8; h++)
        if (hdr.act_sizes[h] != k_act_sizes[h]) {
            fprintf(stderr, "FAIL verify act_sizes[%d]=%u\n", h, hdr.act_sizes[h]);
            goto out;
        }
    offs = (int64_t *)malloc((size_t)(hdr.num_eps + 1) * sizeof(int64_t));
    if (!offs || fread(offs, sizeof(int64_t), (size_t)hdr.num_eps + 1, f) != hdr.num_eps + 1u) {
        fprintf(stderr, "FAIL verify offsets\n");
        goto out;
    }
    if (offs[0] != 0 || (uint64_t)offs[hdr.num_eps] != hdr.total_frames) {
        fprintf(stderr, "FAIL verify offsets ends\n");
        goto out;
    }
    for (i = 0; i < hdr.num_eps; i++)
        if (offs[i + 1] <= offs[i]) {
            fprintf(stderr, "FAIL verify empty / decreasing episode %llu\n", (unsigned long long)i);
            goto out;
        }
    if (stat(path, &stt) != 0)
        goto out;
    want = sizeof(hdr) + (uint64_t)(hdr.num_eps + 1) * sizeof(int64_t)
         + hdr.total_frames * ((uint64_t)TR_BOSS_OBS * sizeof(float) + TR_BOSS_ACT);
    if ((uint64_t)stt.st_size != want) {
        fprintf(stderr, "FAIL verify size %llu != %llu\n", (unsigned long long)stt.st_size,
                (unsigned long long)want);
        goto out;
    }
    buf = (float *)malloc((size_t)4096 * TR_BOSS_OBS * sizeof(float));
    acts = (uint8_t *)malloc((size_t)hdr.total_frames * TR_BOSS_ACT);
    if (!buf || !acts)
        goto out;
    for (i = 0; i < hdr.total_frames;) {
        uint64_t n = hdr.total_frames - i < 4096 ? hdr.total_frames - i : 4096, j;
        if (fread(buf, sizeof(float), (size_t)(n * TR_BOSS_OBS), f) != n * TR_BOSS_OBS) {
            fprintf(stderr, "FAIL verify obs read\n");
            goto out;
        }
        for (j = 0; j < n * TR_BOSS_OBS; j++)
            if (!isfinite(buf[j]))
                nonfinite++;
        i += n;
    }
    if (fread(acts, 1, (size_t)hdr.total_frames * TR_BOSS_ACT, f)
        != hdr.total_frames * TR_BOSS_ACT) {
        fprintf(stderr, "FAIL verify act read\n");
        goto out;
    }
    for (i = 0; i < hdr.total_frames; i++)
        for (h = 0; h < TR_BOSS_ACT; h++) {
            uint8_t a = acts[i * TR_BOSS_ACT + (uint64_t)h];
            if (a >= k_act_sizes[h])
                badact++;
            else
                hist[h][a]++;
        }
    if (nonfinite || badact) {
        fprintf(stderr, "FAIL verify nonfinite_obs=%llu illegal_actions=%llu\n",
                (unsigned long long)nonfinite, (unsigned long long)badact);
        goto out;
    }
    if (!quiet) {
        printf("VERIFY OK %s eps=%u frames=%llu obs_dim=%u num_atns=%u act_sizes=3,3,2,16,4,3 "
               "nonfinite=0 illegal=0 bytes=%llu\n", path, hdr.num_eps,
               (unsigned long long)hdr.total_frames, hdr.obs_dim, hdr.num_atns,
               (unsigned long long)stt.st_size);
        for (h = 0; h < TR_BOSS_ACT; h++) {
            uint32_t a;
            printf("  head%d", h);
            for (a = 0; a < k_act_sizes[h]; a++)
                printf(" %.3f", (double)hist[h][a] / (double)hdr.total_frames);
            printf("\n");
        }
    }
    rc = 0;
out:
    free(offs);
    free(buf);
    free(acts);
    fclose(f);
    return rc;
}

/* ---- driver ---------------------------------------------------------- */

static int br_cmp_dmg(const void *a, const void *b)
{
    const br_ep_t *x = (const br_ep_t *)a, *y = (const br_ep_t *)b;
    return y->dmg - x->dmg;
}

static int br_cmp_order(const void *a, const void *b)
{
    const br_ep_t *x = (const br_ep_t *)a, *y = (const br_ep_t *)b;
    return x->world != y->world ? x->world - y->world : x->ep - y->ep;
}

static int br_record(const br_cfg_t *c)
{
    int n_jobs = c->n_scen * c->eps_per_world, next = 0, running = 0, failed = 0, i;
    char tmpdir[1024], path[1200];
    br_ep_t *eps = (br_ep_t *)calloc((size_t)n_jobs, sizeof(br_ep_t));
    br_ep_t *keep = (br_ep_t *)calloc((size_t)n_jobs, sizeof(br_ep_t));
    int n_ok = 0, n_keep = 0, kills = 0, deaths = 0, timeouts = 0, despawns = 0, errs = 0;
    double t0 = now_s(), sum_dmg = 0.0, sum_len = 0.0, sum_taken = 0.0;
    int64_t frames = 0;
    lbc_header_t hdr;
    FILE *out;
    char out_tmp[1100];

    if (!eps || !keep)
        return 1;
    snprintf(tmpdir, sizeof(tmpdir), "%s.parts.%d", c->out, (int)getpid());
    if (mkdir(tmpdir, 0755) != 0 && errno != EEXIST) {
        perror("mkdir");
        return 1;
    }
    fflush(stdout);
    while (next < n_jobs || running > 0) {
        while (next < n_jobs && running < c->jobs) {
            int w = next / c->eps_per_world, e = next % c->eps_per_world;
            pid_t pid;
            snprintf(path, sizeof(path), "%s/w%03d_e%03d.bin", tmpdir, w, e);
            pid = fork();
            if (pid < 0) {
                perror("fork");
                return 1;
            }
            if (pid == 0)
                _exit(br_run_episode(c, w, e, path));
            next++;
            running++;
        }
        {
            int status = 0;
            pid_t pid = wait(&status);
            if (pid < 0)
                break;
            running--;
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
                failed++;
        }
    }
    for (i = 0; i < n_jobs; i++) {
        int w = i / c->eps_per_world, e = i % c->eps_per_world;
        FILE *f;
        snprintf(path, sizeof(path), "%s/w%03d_e%03d.bin", tmpdir, w, e);
        f = fopen(path, "rb");
        if (!f || fread(&eps[n_ok], sizeof(br_ep_t), 1, f) != 1) {
            if (f)
                fclose(f);
            continue;
        }
        fclose(f);
        {
            const br_ep_t *r = &eps[n_ok];
            if (r->err)
                errs++;
            else if (r->outcome == TR_BOSS_OUT_KILL)
                kills++;
            else if (r->outcome == TR_BOSS_OUT_DEATH)
                deaths++;
            else if (r->outcome == TR_BOSS_OUT_DESPAWN)
                despawns++;
            else
                timeouts++;
            if (!c->quiet)
                printf("EP world=%d ep=%d len=%d outcome=%d err=%d dmg=%d taken=%d heals=%d "
                       "grapples=%d minions=%d jittered=%d reward=%.2f\n", r->world, r->ep, r->len,
                       r->outcome, r->err, r->dmg, r->taken, r->heals, r->grapples, r->minions,
                       r->jittered, (double)r->reward);
        }
        n_ok++;
    }
    /* Selection. */
    for (i = 0; i < n_ok; i++) {
        const br_ep_t *r = &eps[i];
        if (r->err)
            continue;
        if (r->outcome == TR_BOSS_OUT_KILL || (!c->only_kills && r->dmg >= c->min_dmg))
            keep[n_keep++] = *r;
    }
    if (c->only_kills == 2 && n_keep * 2 < n_ok) {
        br_ep_t *rest = (br_ep_t *)calloc((size_t)n_ok, sizeof(br_ep_t));
        int n_rest = 0;
        for (i = 0; i < n_ok; i++)
            if (!eps[i].err && eps[i].outcome != TR_BOSS_OUT_KILL && eps[i].dmg >= c->min_dmg)
                rest[n_rest++] = eps[i];
        qsort(rest, (size_t)n_rest, sizeof(br_ep_t), br_cmp_dmg);
        for (i = 0; i < n_rest && n_keep * 2 < n_ok; i++)
            keep[n_keep++] = rest[i];
        free(rest);
    }
    qsort(keep, (size_t)n_keep, sizeof(br_ep_t), br_cmp_order);
    if (n_keep == 0) {
        fprintf(stderr, "FAIL no episode passed the filter (ok=%d kills=%d)\n", n_ok, kills);
        return 1;
    }
    /* Write LBC1: header, offsets, obs (streamed), labels. */
    snprintf(out_tmp, sizeof(out_tmp), "%s.tmp", c->out);
    out = fopen(out_tmp, "wb");
    if (!out) {
        perror("fopen out");
        return 1;
    }
    {
        int64_t *offs = (int64_t *)calloc((size_t)n_keep + 1, sizeof(int64_t));
        float *obuf = (float *)malloc((size_t)c->max_steps * TR_BOSS_OBS * sizeof(float));
        uint8_t *abuf = (uint8_t *)malloc((size_t)c->max_steps * TR_BOSS_ACT);
        int pass;
        for (i = 0; i < n_keep; i++) {
            offs[i + 1] = offs[i] + keep[i].len;
            sum_dmg += keep[i].dmg;
            sum_len += keep[i].len;
            sum_taken += keep[i].taken;
        }
        frames = offs[n_keep];
        memset(&hdr, 0, sizeof(hdr));
        memcpy(hdr.magic, "LBC1", 4);
        hdr.version = 1;
        hdr.num_eps = (uint32_t)n_keep;
        hdr.obs_dim = TR_BOSS_OBS;
        hdr.num_atns = TR_BOSS_ACT;
        memcpy(hdr.act_sizes, k_act_sizes, sizeof(hdr.act_sizes));
        hdr.total_frames = (uint64_t)frames;
        fwrite(&hdr, sizeof(hdr), 1, out);
        fwrite(offs, sizeof(int64_t), (size_t)n_keep + 1, out);
        for (pass = 0; pass < 2; pass++) {
            for (i = 0; i < n_keep; i++) {
                br_ep_t r;
                FILE *f;
                size_t no = (size_t)keep[i].len * TR_BOSS_OBS, na = (size_t)keep[i].len * TR_BOSS_ACT;
                snprintf(path, sizeof(path), "%s/w%03d_e%03d.bin", tmpdir, keep[i].world, keep[i].ep);
                f = fopen(path, "rb");
                if (!f || fread(&r, sizeof(r), 1, f) != 1 || fread(obuf, sizeof(float), no, f) != no
                    || fread(abuf, 1, na, f) != na) {
                    fprintf(stderr, "FAIL reread %s\n", path);
                    return 1;
                }
                fclose(f);
                if (pass == 0)
                    fwrite(obuf, sizeof(float), no, out);
                else
                    fwrite(abuf, 1, na, out);
            }
        }
        free(offs);
        free(obuf);
        free(abuf);
    }
    if (fclose(out) != 0 || rename(out_tmp, c->out) != 0) {
        perror("write out");
        return 1;
    }
    for (i = 0; i < n_jobs; i++) {
        snprintf(path, sizeof(path), "%s/w%03d_e%03d.bin", tmpdir, i / c->eps_per_world,
                 i % c->eps_per_world);
        unlink(path);
    }
    rmdir(tmpdir);
    if (br_verify(c->out, 1) != 0)
        return 1;
    {
        struct stat stt;
        stat(c->out, &stt);
        printf("RECORD boss=%s out=%s worlds=%d episodes=%d ok=%d job_fail=%d kills=%d deaths=%d "
               "despawns=%d timeouts=%d tick_errs=%d kill_rate=%.3f kept=%d frames=%lld "
               "mean_len=%.0f mean_dmg=%.0f mean_taken=%.0f bytes=%lld wall_s=%.1f\n",
               c->boss_name, c->out, c->n_scen, n_jobs, n_ok, failed, kills, deaths, despawns,
               timeouts, errs, n_ok ? (double)kills / (double)n_ok : 0.0, n_keep,
               (long long)frames, sum_len / n_keep, sum_dmg / n_keep, sum_taken / n_keep,
               (long long)stt.st_size, now_s() - t0);
    }
    return 0;
}

/* A path component s10001..s10999 (mt_env.c mt_is_holdout_path seeds). */
static int br_holdout_seed(const char *path)
{
    const char *s = path;
    while ((s = strstr(s, "/s1")) != NULL) {
        char *end;
        long v = strtol(s + 2, &end, 10);
        if (end - (s + 2) == 5 && v >= 10001 && v <= 10999 && (*end == '/' || *end == 0))
            return 1;
        s += 2;
    }
    return 0;
}

static int br_read_list(const char *path, char ***out)
{
    FILE *f = fopen(path, "r");
    char line[2048];
    char **v = (char **)calloc(BR_MAX_WORLDS, sizeof(char *));
    int n = 0;
    if (!f || !v) {
        fprintf(stderr, "FAIL open scenarios file %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof(line), f) && n < BR_MAX_WORLDS) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' '))
            line[--l] = 0;
        if (l == 0 || line[0] == '#')
            continue;
        /* Training data only: refuse the holdout banks (mt_env eval guard). */
        if (strstr(line, "holdout") || br_holdout_seed(line)) {
            fprintf(stderr, "FAIL refusing holdout scenario %s\n", line);
            fclose(f);
            return -1;
        }
        v[n++] = strdup(line);
    }
    fclose(f);
    *out = v;
    return n;
}

static int br_boss_arg(const char *s, const char **name)
{
    if (!strcmp(s, "ks") || !strcmp(s, "king_slime")) { *name = "king_slime"; return TR_BOSS_KING_SLIME; }
    if (!strcmp(s, "eoc")) { *name = "eoc"; return TR_BOSS_EOC; }
    if (!strcmp(s, "qb") || !strcmp(s, "queen_bee")) { *name = "queen_bee"; return TR_BOSS_QUEEN_BEE; }
    if (!strcmp(s, "wof")) { *name = "wof"; return TR_BOSS_WOF; }
    return -1;
}

static int br_self_test(br_cfg_t *c, const char *list)
{
    char def[1024], out[256];
    char **scen = NULL;
    int n, rc;
    if (!list) {
        snprintf(def, sizeof(def), "%s/out/bossbank/king_slime/train_8.txt", LUMINITE_ROOT);
        list = def;
    }
    n = br_read_list(list, &scen);
    if (n <= 0)
        return 1;
    c->scen = scen;
    c->n_scen = n < 2 ? n : 2;
    c->boss_type = TR_BOSS_KING_SLIME;
    c->boss_name = "king_slime";
    c->eps_per_world = 2;
    c->max_steps = 240;
    c->min_dmg = 0;
    c->only_kills = 0;
    c->jitter = 0.08f;
    c->quiet = 1;
    snprintf(out, sizeof(out), "/tmp/boss_record_selftest_%d.lbc", (int)getpid());
    c->out = out;
    rc = br_record(c);
    if (rc == 0)
        rc = br_verify(out, 0);
    remove(out);
    printf("%s boss_record self-test (obs_dim=%d num_atns=%d LBC1 finite obs, legal actions)\n",
           rc == 0 ? "PASS" : "FAIL", TR_BOSS_OBS, TR_BOSS_ACT);
    return rc;
}

int main(int argc, char **argv)
{
    br_cfg_t c;
    const char *boss = NULL, *list = NULL, *verify = NULL;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN);
    int i, self_test = 0;

    memset(&c, 0, sizeof(c));
    c.eps_per_world = 4;
    c.jitter = 0.08f;
    c.max_steps = 2400;
    c.frame_skip = 2;
    c.min_dmg = 500;
    c.jobs = ncpu > 32 ? 32 : (int)(ncpu > 0 ? ncpu : 1);
    c.seed = 42;
    c.skip_light = 1;
    c.skip_dust = 1;
    c.skip_dirty = 1;
    c.liquid_radius = 200;
    c.qb_tactics = 3;
    c.client = 1;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--self-test")) { self_test = 1; continue; }
        if (!v) goto usage;
        if (!strcmp(a, "--boss")) boss = v;
        else if (!strcmp(a, "--scenarios-file")) list = v;
        else if (!strcmp(a, "--out")) c.out = v;
        else if (!strcmp(a, "--verify")) verify = v;
        else if (!strcmp(a, "--episodes-per-world")) c.eps_per_world = atoi(v);
        else if (!strcmp(a, "--eps-jitter")) c.jitter = (float)atof(v);
        else if (!strcmp(a, "--max-steps")) c.max_steps = atoi(v);
        else if (!strcmp(a, "--frame-skip")) c.frame_skip = atoi(v);
        else if (!strcmp(a, "--min-dmg")) c.min_dmg = atoi(v);
        else if (!strcmp(a, "--keep-only-kills")) c.only_kills = atoi(v);
        else if (!strcmp(a, "--jobs")) c.jobs = atoi(v);
        else if (!strcmp(a, "--seed")) c.seed = strtoull(v, NULL, 10);
        else if (!strcmp(a, "--skip-light")) c.skip_light = atoi(v);
        else if (!strcmp(a, "--skip-dust")) c.skip_dust = atoi(v);
        else if (!strcmp(a, "--skip-dirty")) c.skip_dirty = atoi(v);
        else if (!strcmp(a, "--liquid-radius")) c.liquid_radius = atoi(v);
        else if (!strcmp(a, "--qb-tactics")) c.qb_tactics = atoi(v);
        else if (!strcmp(a, "--client")) c.client = atoi(v);
        else if (!strcmp(a, "--quiet")) c.quiet = atoi(v);
        else goto usage;
        i++;
    }
    if (verify)
        return br_verify(verify, 0);
    if (c.jobs < 1 || c.eps_per_world < 1 || c.max_steps < 1 || c.frame_skip < 1
        || c.jitter < 0.0f || c.jitter > 1.0f)
        goto usage;
    if (self_test)
        return br_self_test(&c, list);
    if (!boss || !list || !c.out || (c.boss_type = br_boss_arg(boss, &c.boss_name)) < 0)
        goto usage;
    c.n_scen = br_read_list(list, &c.scen);
    if (c.n_scen <= 0)
        return 1;
    return br_record(&c);
usage:
    fprintf(stderr,
            "usage: boss_record --boss ks|eoc|qb|wof --scenarios-file LIST --out FILE.lbc\n"
            "         [--episodes-per-world 4] [--eps-jitter 0.08] [--max-steps 2400]\n"
            "         [--frame-skip 2] [--min-dmg 500] [--keep-only-kills 0|1|2] [--jobs N]\n"
            "         [--seed 42] [--skip-light 1] [--skip-dust 1] [--skip-dirty 1]\n"
            "         [--liquid-radius 200] [--qb-tactics 3] [--client 1] [--quiet 0]\n"
            "       boss_record --verify FILE.lbc\n"
            "       boss_record --self-test [--scenarios-file LIST]\n");
    return 2;
}
