/*
 * boss_smoke: full-kill, zero-UNIMPLEMENTED gate for one boss scenario.
 *
 *   boss_smoke --scen SCENARIO_DIR --boss king_slime|eoc|queen_bee|eow|wof
 *              [--max-ticks N] [--summon item|spawn] [--quiet 1] [--trace 1]
 *              [--slot K] [--standoff TILES] [--strafe TILES] [--minion-range TILES]
 *              [--hp-pct P]
 *
 * Client-faithful full mode (tr_boss_setup_ex: client 1, player_update_full
 * 1, ded_serv 0, arena 0). Every input goes through the legal boss action
 * space (tr_boss_step):
 *   1. QuickGrapple aimed straight up: a hook projectile must launch and
 *      latch (Player.grapCount > 0); jump releases it.
 *   2. Summon: hotbar slot 3 used (Slime Crown / Suspicious Looking Eye /
 *      Abeemination / Worm Food), or for wof the Guide Voodoo Doll thrown
 *      into the bridge's lava pit (Item.cs 49554 -> NPC.SpawnWOF).
 *      --summon spawn uses tr_boss_spawn (NPC.SpawnOnPlayer) instead.
 *   3. A scripted kite: keep a stand-off distance (Queen Bee: strafe the
 *      arena end to end), lead-aim the 16-direction compass at the boss or
 *      at a minion inside the minion range, hold the Minishark, jump what a
 *      constant-velocity forecast says will hit, QuickHeal when hurt (the
 *      first heal is checked: life rises, Potion Sickness 21 set).
 * Exit 0 (PASS): every tick rc == TR_TICK_OK (no UNIMPLEMENTED), the boss
 * reaches 0 HP (outcome KILL) and its downed flag is set (Main.hardMode for
 * wof). Exit 3: every tick clean but the scripted bot lost. Exit 1: a tick
 * error (sim->err names the C# site), setup, summon or check failure.
 */

#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "terraria/boss_env.h"
#include "terraria/checkpoint.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#define SM_ARENA ((size_t)3 * 1024 * 1024 * 1024)
#define SM_PI 3.14159265358979323846

enum { SM_BUFF_POTION_SICK = 21, SM_AIM_UP = 12 };

typedef struct {
    tr_tick_sim_t *sim;
    tr_boss_state_t st;
    float obs[TR_BOSS_OBS];
    float cobs[TR_BOSS_CRITIC_OBS];
    double reward;
    int32_t obs_bad;
    int quiet;
} sm_t;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static int sm_step(sm_t *s, const int32_t act[TR_BOSS_ACT])
{
    int rc = tr_boss_step(s->sim, &s->st, act);
    int k;
    if (rc != TR_TICK_OK) {
        printf("FAIL tick=%d rc=%d err=%s\n", (int)s->st.ticks, rc, s->sim->err);
        return rc;
    }
    s->reward += (double)tr_boss_reward(s->sim, &s->st);
    tr_boss_observe_actor(s->sim, &s->st, s->obs);
    tr_boss_observe_critic(s->sim, &s->st, s->cobs);
    for (k = 0; k < TR_BOSS_OBS; k++)
        if (!isfinite(s->obs[k]))
            s->obs_bad++;
    for (k = 0; k < TR_BOSS_CRITIC_OBS; k++)
        if (!isfinite(s->cobs[k]))
            s->obs_bad++;
    return TR_TICK_OK;
}

static int32_t sm_dir(float dx, float dy)
{
    double a = atan2((double)dy, (double)dx);
    int32_t d = (int32_t)lround(a / (SM_PI / 8.0));
    return ((d % 16) + 16) % 16;
}

static float sm_px(const tr_tick_player_t *p)
{
    return p->position.x + (float)p->width * 0.5f;
}

static float sm_py(const tr_tick_player_t *p)
{
    return p->position.y + (float)p->height * 0.5f;
}

static int sm_hook_active(const tr_tick_sim_t *sim)
{
    int32_t i;
    for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        if (q->active && q->owner == 0 && q->type >= 0 && q->type < 1022
            && sim->world.proj_hook[q->type])
            return q->type;
    }
    return 0;
}

static int sm_has_buff(const tr_tick_player_t *p, int32_t type)
{
    int k;
    for (k = 0; k < 44; k++)
        if (p->buff_type[k] == type && p->buff_time[k] > 0)
            return 1;
    return 0;
}

/* A hostile NPC or projectile on a course to touch the player within the
 * next 14 ticks (26 for the boss: dashes), constant-velocity forecast,
 * 12 px margin. */
static int sm_threat(const tr_tick_sim_t *sim, int32_t boss_type)
{
    const tr_tick_player_t *p = &sim->players[0];
    int32_t i, t;
    for (i = 0; i < sim->npc_count + sim->projectile_count; i++) {
        float x, y, w, h, vx, vy;
        if (i < sim->npc_count) {
            const tr_tick_npc_t *q;
            if (i >= TR_TICK_SIM_NPC_CAP)
                continue;
            q = &sim->npcs[i];
            if (!q->active || q->friendly || q->town_npc || q->damage <= 0)
                continue;
            if (boss_type == TR_BOSS_WOF && tr_boss_is_part(boss_type, q->type))
                continue; /* the Wall itself is kept away by the stand-off */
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
        int32_t horizon = i < sim->npc_count && tr_boss_is_part(boss_type, sim->npcs[i].type)
            ? 26 : 14;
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

static int32_t sm_near_minion(const tr_tick_sim_t *sim, int32_t boss_type, float range)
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
        d = hypotf(q->position.x + (float)q->width * 0.5f - sm_px(p),
                   q->position.y + (float)q->height * 0.5f - sm_py(p));
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

/* --trace 1: the nearest hostile NPC and projectile at each hit. */
static void sm_trace_hurt(const tr_tick_sim_t *sim, int lost, int32_t tick)
{
    const tr_tick_player_t *p = &sim->players[0];
    float px = sm_px(p), py = sm_py(p), bn = 1e9f, bp = 1e9f;
    int32_t i, tn = -1, tp = -1;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *q = &sim->npcs[i];
        float d;
        if (!q->active || q->friendly || q->town_npc)
            continue;
        d = hypotf(q->position.x + (float)q->width * 0.5f - px,
                   q->position.y + (float)q->height * 0.5f - py);
        if (d < bn) {
            bn = d;
            tn = q->type;
        }
    }
    for (i = 0; i < sim->projectile_count && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];
        float d;
        if (!q->active || !q->hostile)
            continue;
        d = hypotf(q->position.x + (float)q->width * 0.5f - px,
                   q->position.y + (float)q->height * 0.5f - py);
        if (d < bp) {
            bp = d;
            tp = q->type;
        }
    }
    printf("  hurt t=%d lost=%d life=%d npc=%d@%.0f proj=%d@%.0f tile=(%.0f,%.0f) "
           "fall_start=%d vy=%.1f\n", (int)tick, lost, (int)p->stat_life, (int)tn, (double)bn,
           (int)tp, (double)bp, (double)(px / 16.0f), (double)(py / 16.0f),
           (int)p->fall_start, (double)p->velocity.y);
}

/* 1. QuickGrapple straight up at the platform tier, latch, release. */
static int sm_grapple(sm_t *s, int *hook_type, int *latched_tick)
{
    int32_t act[TR_BOSS_ACT] = {0, 0, 0, SM_AIM_UP, 0, 0};
    int t, rc;
    *hook_type = 0;
    *latched_tick = -1;
    for (t = 0; t < 10; t++) { /* settle on the ground */
        rc = sm_step(s, act);
        if (rc)
            return rc;
    }
    for (t = 0; t < 90 && *latched_tick < 0; t++) {
        act[5] = t < 2 ? TR_BOSS_UTIL_QUICKGRAPPLE : TR_BOSS_UTIL_NONE;
        rc = sm_step(s, act);
        if (rc)
            return rc;
        if (!*hook_type)
            *hook_type = sm_hook_active(s->sim);
        if (s->sim->players[0].grap_count > 0)
            *latched_tick = t;
    }
    /* Release: jump off the hook, then fall back down. */
    act[5] = 0;
    for (t = 0; t < 90; t++) {
        act[1] = t < 2 ? TR_BOSS_VERT_JUMP : TR_BOSS_VERT_NONE;
        rc = sm_step(s, act);
        if (rc)
            return rc;
    }
    return TR_TICK_OK;
}

/* 2. Summon with the real item. */
static int sm_summon(sm_t *s, int via_spawn, int *summon_tick)
{
    tr_tick_sim_t *sim = s->sim;
    int32_t act[TR_BOSS_ACT] = {0, 0, 0, SM_AIM_UP, 3, 0};
    int32_t parts = 0;
    int t, rc;

    *summon_tick = -1;
    if (via_spawn) {
        rc = tr_boss_spawn(sim, &s->st);
        if (rc)
            return rc;
        *summon_tick = s->st.ticks;
        return TR_TICK_OK;
    }
    if (s->st.boss_type == TR_BOSS_WOF) {
        /* Walk west to the lava pit edge (the pit is 4..12 tiles west of the
         * start), face it, throw the doll (Player.controlThrow drops the
         * held item forward). */
        float start_x = sm_px(&sim->players[0]);
        for (t = 0; t < 600; t++) {
            const tr_tick_player_t *p = &sim->players[0];
            act[0] = sm_px(p) > start_x - 2.0f * 16.0f ? TR_BOSS_MOVE_LEFT : TR_BOSS_MOVE_NONE;
            act[4] = 3;
            if (act[0] == TR_BOSS_MOVE_NONE && p->velocity.x == 0.0f && p->direction < 0
                && p->inventory[3].type == 267 && p->selected_item == 3) {
                /* The throw key is outside the 6-head space: the smoke
                 * drives it directly, the same Player.controlThrow input. */
                tr_tick_action_t ta;
                tr_boss_build_action(sim, act, &ta);
                ta.throw_key = 1;
                rc = tr_client_frame_before_tick(sim, 0);
                if (rc == TR_TICK_OK)
                    rc = tr_tick_apply_action(sim, &ta);
                if (rc == TR_TICK_OK) {
                    tr_client_frame_after_action(sim, 0, 0);
                    rc = tr_tick_run_in_world(sim);
                }
                sim->players[0].is_controlled_by_film = 0;
                sim->world.ded_serv = sim->client.on ? 0 : 1;
                s->st.ticks++;
                if (rc != TR_TICK_OK) {
                    printf("FAIL throw tick=%d rc=%d err=%s\n", (int)s->st.ticks, rc, sim->err);
                    return rc;
                }
                s->reward += (double)tr_boss_reward(sim, &s->st);
            } else {
                rc = sm_step(s, act);
                if (rc)
                    return rc;
            }
            (void)tr_boss_life(sim, s->st.boss_type, NULL, &parts);
            if (parts > 0) {
                *summon_tick = s->st.ticks;
                return TR_TICK_OK;
            }
        }
        return TR_TICK_OK;
    }
    for (t = 0; t < 300; t++) {
        act[2] = (t % 20) < 10 ? TR_BOSS_USE_LEFT : TR_BOSS_USE_NONE;
        rc = sm_step(s, act);
        if (rc)
            return rc;
        (void)tr_boss_life(sim, s->st.boss_type, NULL, &parts);
        if (parts > 0) {
            *summon_tick = s->st.ticks;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

int main(int argc, char **argv)
{
    const char *scen = NULL, *boss = NULL, *summon = "item";
    int32_t max_ticks = 36000, boss_type;
    tr_tick_checkpoint_t ck;
    tr_ck_arena_t arena;
    sm_t s;
    char err[512];
    void *mem;
    int i, rc, hook_type = 0, latched = -1, summon_tick = -1;
    int heal_tick = -1, heal_delta = 0, heal_sick = 0, phase2_tick = -1, stuck = 0;
    int32_t life, lmax = 0, parts = 0, min_life;
    int trace = 0, prev_jump = 0, want_tiles = 0, minion_tiles = -1;
    int strafe = -1, strafe_dir = TR_BOSS_MOVE_RIGHT;
    int32_t weapon_slot = 0, hp_pct = 100;
    float home_x, start_x;
    double t0 = now_s(), t_fight;
    int pass;

    memset(&s, 0, sizeof(s));
    for (i = 1; i < argc; i++) {
        if (i + 1 < argc && strcmp(argv[i], "--scen") == 0)
            scen = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--boss") == 0)
            boss = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--max-ticks") == 0)
            max_ticks = (int32_t)atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--summon") == 0)
            summon = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--quiet") == 0)
            s.quiet = atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--standoff") == 0)
            want_tiles = atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--strafe") == 0)
            strafe = atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--minion-range") == 0)
            minion_tiles = atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--slot") == 0)
            weapon_slot = (int32_t)atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--hp-pct") == 0)
            hp_pct = (int32_t)atoi(argv[++i]);
        else if (i + 1 < argc && strcmp(argv[i], "--trace") == 0)
            trace = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: boss_smoke --scen DIR --boss NAME [--max-ticks N] "
                            "[--summon item|spawn] [--quiet 1] [--trace 1] [--slot K] "
                            "[--standoff T] [--strafe T] [--minion-range T] [--hp-pct P]\n");
            return 2;
        }
    }
    boss_type = tr_boss_type_from_name(boss);
    if (!scen || boss_type < 0)
        return 2;

    mem = malloc(SM_ARENA);
    s.sim = (tr_tick_sim_t *)calloc(1, sizeof(*s.sim));
    if (!mem || !s.sim)
        return 1;
    tr_ck_arena_init(&arena, mem, SM_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(s.sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        printf("FAIL load %s rc=%d %s\n", scen, rc, err);
        return 1;
    }
    rc = tr_tick_sim_load(s.sim, &ck);
    if (rc != TR_TICK_OK) {
        printf("FAIL sim_load %s\n", s.sim->err);
        return 1;
    }
    /* hp_pct < 100 is the training curriculum (not eval): the boss comes
     * from tr_boss_spawn with its life scaled. Used to check the kill path
     * (death events, loot, StartHardmode) where the scripted bot loses. */
    if (hp_pct <= 0 || hp_pct > 100)
        hp_pct = 100;
    if (hp_pct < 100)
        summon = "spawn";
    rc = tr_boss_setup_ex(s.sim, &ck, &s.st, boss_type, hp_pct, max_ticks,
                          (hp_pct == 100 ? TR_BOSS_F_EVAL : 0u) | TR_BOSS_F_NO_SPAWN);
    if (rc != TR_TICK_OK) {
        printf("FAIL setup rc=%d %s\n", rc, s.sim->err);
        return 1;
    }
    if (!s.quiet)
        printf("setup boss=%s client=%d player_full=%d ded_serv=%d arena_no_spawns=%d "
               "life=%d/%d defense_items=%d,%d,%d day=%d time=%.0f\n",
               tr_boss_name(boss_type), s.sim->client.on, s.sim->player_update_full,
               (int)s.sim->world.ded_serv, s.sim->arena_no_spawns,
               (int)s.sim->players[0].stat_life, (int)s.sim->players[0].stat_life_max2,
               (int)s.sim->players[0].armor_type[0], (int)s.sim->players[0].armor_type[1],
               (int)s.sim->players[0].armor_type[2], (int)s.sim->world.day_time,
               s.sim->world.time);

    if (strafe < 0)
        strafe = boss_type == TR_BOSS_QUEEN_BEE ? 28 : 0;
    if (minion_tiles < 0)
        minion_tiles = boss_type == TR_BOSS_QUEEN_BEE ? 6 : 12;
    start_x = sm_px(&s.sim->players[0]);
    rc = sm_grapple(&s, &hook_type, &latched);
    if (rc)
        return 1;
    rc = sm_summon(&s, strcmp(summon, "spawn") == 0, &summon_tick);
    if (rc)
        return 1;
    if (summon_tick < 0) {
        printf("FAIL summon: no %s part after the summon item\n", tr_boss_name(boss_type));
        return 1;
    }
    life = tr_boss_life(s.sim, boss_type, &lmax, &parts);
    min_life = life;
    if (!s.quiet)
        printf("summon tick=%d via=%s boss_life=%d/%d parts=%d hook_type=%d latched_tick=%d\n",
               summon_tick, summon, (int)life, (int)lmax, (int)parts, hook_type, latched);

    /* 3. Scripted kite and shoot. */
    t_fight = now_s();
    home_x = start_x;
    while (s.st.outcome == TR_BOSS_RUNNING && s.st.ticks < max_ticks) {
        tr_tick_sim_t *sim = s.sim;
        const tr_tick_player_t *p = &sim->players[0];
        int32_t main = tr_boss_main_slot(sim, boss_type);
        int32_t act[TR_BOSS_ACT] = {0, 0, 1, 0, weapon_slot, 0};
        float pre_life = (float)p->stat_life;
        int pre_potions = 0, k;

        for (k = 0; k < 58; k++)
            if (p->inventory[k].potion && p->inventory[k].heal_life > 0)
                pre_potions += p->inventory[k].stack;
        if (main >= 0) {
            const tr_tick_npc_t *b = &sim->npcs[main];
            float bx = b->position.x + (float)b->width * 0.5f;
            float by = b->position.y + (float)b->height * 0.5f;
            float dx = bx - sm_px(p), dy = by - sm_py(p);
            float want = want_tiles > 0 ? (float)want_tiles * 16.0f
                       : boss_type == TR_BOSS_WOF ? 40.0f * 16.0f
                       : boss_type == TR_BOSS_KING_SLIME ? 16.0f * 16.0f : 20.0f * 16.0f;
            float adx = fabsf(dx);
            if (boss_type == TR_BOSS_WOF) {
                /* The Wall spans the screen: aim level, retreat along the
                 * bridge while it is closer than the stand-off. */
                dy = 0.0f;
                act[0] = adx < want ? (dx > 0 ? TR_BOSS_MOVE_LEFT : TR_BOSS_MOVE_RIGHT) : 0;
            } else if (adx < want)
                act[0] = dx > 0 ? TR_BOSS_MOVE_LEFT : TR_BOSS_MOVE_RIGHT;
            else if (adx > want + 14.0f * 16.0f)
                act[0] = dx > 0 ? TR_BOSS_MOVE_RIGHT : TR_BOSS_MOVE_LEFT;
            /* Leash to the arena (+-28 tiles of the start; the Queen Bee
             * enrages outside the Jungle): turn and run under the boss. */
            if (boss_type != TR_BOSS_WOF) {
                float off = sm_px(p) - home_x;
                if (strafe) {
                    /* Never stand still: run the arena end to end (aimed
                     * stingers and dashes land where the player was). */
                    if (off < -(float)strafe * 16.0f)
                        strafe_dir = TR_BOSS_MOVE_RIGHT;
                    else if (off > (float)strafe * 16.0f)
                        strafe_dir = TR_BOSS_MOVE_LEFT;
                    act[0] = strafe_dir;
                }
                if (off < -28.0f * 16.0f && act[0] == TR_BOSS_MOVE_LEFT)
                    act[0] = TR_BOSS_MOVE_RIGHT;
                else if (off > 28.0f * 16.0f && act[0] == TR_BOSS_MOVE_RIGHT)
                    act[0] = TR_BOSS_MOVE_LEFT;
            }
            /* Lead the target by one bullet flight (about 12 px/tick). */
            {
                float tf = hypotf(dx, dy) / 12.0f;
                if (tf > 40.0f)
                    tf = 40.0f;
                act[3] = sm_dir(dx + b->velocity.x * tf,
                                boss_type == TR_BOSS_WOF ? 0.0f : dy + b->velocity.y * tf);
            }
            /* Minions inside 12 tiles first (bees and slimes soak bullets
             * and do most of the chip damage). */
            {
                int32_t mi = sm_near_minion(sim, boss_type, (float)minion_tiles * 16.0f);
                if (mi >= 0) {
                    const tr_tick_npc_t *m = &sim->npcs[mi];
                    act[3] = sm_dir(m->position.x + (float)m->width * 0.5f - sm_px(p),
                                    m->position.y + (float)m->height * 0.5f - sm_py(p));
                }
            }
            if (phase2_tick < 0 && boss_type == TR_BOSS_EOC && b->ai[0] >= 1.0f)
                phase2_tick = s.st.ticks;
        }
        /* Dodge: jump (and double jump) over what is about to hit. */
        /* Grounded: jump; airborne: a fresh press (the Cloud's double jump). */
        if (sm_threat(sim, boss_type)
            && (p->velocity.y == 0.0f || (!prev_jump && p->velocity.y > 0.0f)))
            act[1] = TR_BOSS_VERT_JUMP;
        /* Blocked by terrain: jump. */
        if (act[0] && fabsf(p->velocity.x) < 0.5f)
            stuck++;
        else
            stuck = 0;
        if (stuck > 3)
            act[1] = (stuck % 30) < 15 ? TR_BOSS_VERT_JUMP : TR_BOSS_VERT_NONE;
        /* Heals: first one as soon as 50 HP are missing (checked), then
         * below half life. */
        if (p->potion_delay == 0 && pre_potions > 0
            && ((heal_tick < 0 && p->stat_life <= p->stat_life_max2 - 50)
                || p->stat_life * 2 < p->stat_life_max2))
            act[5] = TR_BOSS_UTIL_QUICKHEAL;
        rc = sm_step(&s, act);
        if (rc)
            return 1;
        prev_jump = act[1] == TR_BOSS_VERT_JUMP;
        p = &sim->players[0];
        if (act[5] == TR_BOSS_UTIL_QUICKHEAL && heal_tick < 0 && s.st.heals > 0) {
            heal_tick = s.st.ticks;
            heal_delta = (int)((float)p->stat_life - pre_life);
            heal_sick = sm_has_buff(p, SM_BUFF_POTION_SICK);
        }
        if (trace && (float)p->stat_life < pre_life)
            sm_trace_hurt(sim, (int)(pre_life - (float)p->stat_life), s.st.ticks);
        life = tr_boss_life(sim, boss_type, NULL, &parts);
        if (parts > 0 && life < min_life)
            min_life = life;
        if (!s.quiet && s.st.ticks % 1200 == 0)
            printf("  t=%d boss_life=%d parts=%d player=%d/%d pos=(%.0f,%.0f) grap=%d "
                   "vy=%.2f dmg=%d heals=%d minions=%d\n",
                   (int)s.st.ticks, (int)life, (int)parts, (int)p->stat_life,
                   (int)p->stat_life_max2, (double)(p->position.x / 16.0f),
                   (double)(p->position.y / 16.0f), (int)p->grap_count,
                   (double)p->velocity.y, (int)s.st.dmg_dealt, (int)s.st.heals,
                   (int)s.st.minion_kills);
    }

    {
        const char *out[] = {"running", "kill", "death", "despawn", "timeout"};
        int downed = tr_boss_downed(s.sim, boss_type);
        int heal_ok = heal_tick < 0 || (heal_delta > 0 && heal_sick);
        double fight_s = now_s() - t_fight;
        pass = s.st.outcome == TR_BOSS_OUT_KILL && downed && hook_type > 0 && latched >= 0
               && s.obs_bad == 0 && heal_ok;
        printf("%s boss=%s scen=%s hp_pct=%d outcome=%s ticks=%d summon_tick=%d downed=%d hardmode=%d "
               "unimplemented=0 rc=0 boss_life_max=%d dmg_dealt=%d dmg_taken=%d "
               "player_life=%d/%d heals=%d first_heal(tick=%d delta=%+d potion_sickness=%d) "
               "hook(type=%d latched_tick=%d) grapples=%d phase2_tick=%d minion_kills=%d "
               "reward=%.3f obs_nonfinite=%d sim_tps=%.0f wall_s=%.2f\n",
               pass ? "PASS" : "FAIL", tr_boss_name(boss_type), scen, (int)hp_pct,
               out[s.st.outcome],
               (int)s.st.ticks, summon_tick, downed, (int)s.sim->world.hard_mode,
               (int)s.st.boss_life_max, (int)s.st.dmg_dealt, (int)s.st.dmg_taken,
               (int)s.sim->players[0].stat_life, (int)s.sim->players[0].stat_life_max2,
               (int)s.st.heals, heal_tick, heal_delta, heal_sick, hook_type, latched,
               (int)s.st.grapples, phase2_tick, (int)s.st.minion_kills, s.reward,
               (int)s.obs_bad, fight_s > 0 ? (double)s.st.ticks / fight_s : 0.0,
               now_s() - t0);
    }
    /* 0: kill; 3: every tick clean but the scripted bot lost (death,
     * despawn, timeout): a bot result, not a port failure; 1: a check failed. */
    if (pass)
        return 0;
    if (s.st.outcome != TR_BOSS_OUT_KILL && hook_type > 0 && latched >= 0 && s.obs_bad == 0)
        return 3;
    return 1;
}
