/*
 * test_prog_actions: the legal scripted teacher (prog_teacher.h) proving
 * progression through prog_env on BOTH base-v2 and generated seed 2 (chop ->
 * Work Bench -> stone, and the furnace rungs where the gate requires them),
 * with 0 UNIMPLEMENTED errors and deterministic reruns; plus the ABI checks
 * (aim table, ore/bar totals, critic bits, backpack promotion, shaping).
 */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/item/item.h"
#include "terraria/prog_env.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#include "prog_teacher.h"

#define TPA_ARENA ((size_t)3 * 1024 * 1024 * 1024)

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

typedef struct {
    uint32_t milestones;
    int32_t ticks;
    float total_reward;
    float obs_checksum;
    float critic_checksum;
} run_receipt_t;

/* Runs the shared legal teacher (prog_teacher.h) the way mt_env steps an
 * env: one decision per 4 ticks, the craft head only on the first tick. */
static int run_teacher(const char *scen, int max_ticks, uint32_t require, run_receipt_t *out)
{
    enum { FS = 4 };
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    pt_teacher_t tc;
    float obs[TR_PROG_OBS];
    float cobs[TR_PROG_CRITIC_OBS];
    char err[512];
    int rc;
    float total_rew = 0.0f;
    int last_mode = -1;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 2;
    }

    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load %s: rc=%d %s\n", scen, rc, err);
        free(mem);
        free(sim);
        return 1;
    }
    rc = tr_tick_sim_load(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "FAIL sim_load %s: %s\n", scen, sim->err);
        free(mem);
        free(sim);
        return 1;
    }
    if (tr_prog_setup(sim, &ck, &st, max_ticks) != TR_TICK_OK) {
        fprintf(stderr, "FAIL prog_setup %s: %s\n", scen, sim->err);
        free(mem);
        free(sim);
        return 1;
    }

    pt_reset(&tc, 1, 45);
    tr_prog_observe_actor(sim, &st, obs);
    tr_prog_observe_critic(sim, &st, cobs);
    while (st.ticks < max_ticks && (st.milestones & require) != require) {
        const tr_tick_player_t *pl = &sim->players[0];
        int32_t act[TR_PROG_ACT];
        pt_view_t v;
        int k;

        v.milestones = st.milestones;
        v.cx = pl->position.x + (float)pl->width * 0.5f;
        v.cy = pl->position.y + (float)pl->height * 0.5f;
        v.ticks = st.ticks;
        v.max_ticks = max_ticks;
        v.stall_ticks = 0;
        pt_act(&tc, obs, &v, act);
        if (tc.mode != last_mode) {
            printf("  t=%d mode=%d pos=(%.0f,%.0f) milestones=0x%05x\n", (int)st.ticks,
                   tc.mode, (double)(v.cx / 16.0f), (double)(v.cy / 16.0f),
                   (unsigned)st.milestones);
            last_mode = tc.mode;
        }
        for (k = 0; k < FS; k++) {
            if (k > 0)
                act[5] = TR_PROG_CRAFT_NONE;
            rc = tr_prog_step(sim, &st, act);
            if (rc != TR_TICK_OK) {
                fprintf(stderr, "FAIL tick %d mode=%d rc=%d err=%s\n", (int)st.ticks, tc.mode,
                        rc, sim->err);
                free(mem);
                free(sim);
                return 1;
            }
            total_rew += tr_prog_reward(sim, &st, 1);
            if (sim->players[0].dead || sim->players[0].stat_life <= 0) {
                fprintf(stderr, "FAIL player died at tick %d mode=%d milestones=0x%05x\n",
                        (int)st.ticks, tc.mode, (unsigned)st.milestones);
                free(mem);
                free(sim);
                return 1;
            }
        }
        tr_prog_observe_actor(sim, &st, obs);
        tr_prog_observe_critic(sim, &st, cobs);
    }

    {
        float o_sum = 0.0f;
        float c_sum = 0.0f;
        int k;
        for (k = 0; k < TR_PROG_OBS; k++)
            o_sum += obs[k] * (float)(k + 1);
        for (k = 0; k < TR_PROG_CRITIC_OBS; k++)
            c_sum += cobs[k] * (float)(k + 1);
        out->milestones = st.milestones;
        out->ticks = st.ticks;
        out->total_reward = total_rew;
        out->obs_checksum = o_sum;
        out->critic_checksum = c_sum;
    }

    printf("SCEN %s ticks=%d milestones=0x%05x n=%d reward=%.2f obs_sum=%.4f critic_sum=%.4f "
           "swaps=%d [bench=%d place_bench=%d stone20=%d ore=%d furnace=%d place_furnace=%d "
           "bar=%d]\n",
           scen, (int)st.ticks, (unsigned)st.milestones, __builtin_popcount(st.milestones),
           (double)total_rew, (double)out->obs_checksum, (double)out->critic_checksum,
           (int)st.hotbar_swaps,
           (st.milestones & TR_PROG_M_CRAFT_BENCH) ? 1 : 0,
           (st.milestones & TR_PROG_M_PLACE_BENCH) ? 1 : 0,
           (st.milestones & TR_PROG_M_STONE_20) ? 1 : 0,
           (st.milestones & TR_PROG_M_MINE_ORE) ? 1 : 0,
           (st.milestones & TR_PROG_M_CRAFT_FURNACE) ? 1 : 0,
           (st.milestones & TR_PROG_M_PLACE_FURNACE) ? 1 : 0,
           (st.milestones & TR_PROG_M_METAL_BAR) ? 1 : 0);

    free(mem);
    free(sim);

    if ((out->milestones & require) != require) {
        fprintf(stderr, "FAIL %s missing required milestones: got 0x%05x want 0x%05x\n",
                scen, (unsigned)out->milestones, (unsigned)require);
        return 1;
    }
    return 0;
}

static int dir_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int test_milestones_and_shaping(const char *scen)
{
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    char err[512];
    float r;
    int32_t px;
    int32_t py;
    int i;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 1000) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_milestones_and_shaping load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }

    /* Bucket 0 at spawn. */
    if (tr_prog_sub_bucket(sim, &st) != 0) {
        fprintf(stderr, "FAIL expected sub_bucket 0 at spawn, got %d\n",
                (int)tr_prog_sub_bucket(sim, &st));
        free(mem);
        free(sim);
        return 1;
    }

    /* Anti-rut cap: wood > 50, stone > 40, ore > 24 should cap delta rewards. */
    sim->players[0].inventory[20].type = 9; /* Wood */
    sim->players[0].inventory[20].stack = 50;
    sim->players[0].inventory[21].type = 3; /* Stone */
    sim->players[0].inventory[21].stack = 40;
    sim->players[0].inventory[22].type = 11; /* Iron Ore */
    sim->players[0].inventory[22].stack = 24;
    r = tr_prog_reward(sim, &st, 1);
    if (r <= 0.0f) {
        fprintf(stderr, "FAIL expected positive milestone+shaping reward, got %.3f\n", (double)r);
        free(mem);
        free(sim);
        return 1;
    }
    /* Increase wood/stone/ore past caps: should yield 0 delta reward (same cell). */
    sim->players[0].inventory[20].stack = 80;
    sim->players[0].inventory[21].stack = 90;
    sim->players[0].inventory[22].stack = 60;
    r = tr_prog_reward(sim, &st, 1);
    if (fabsf(r) > 1e-5f) {
        fprintf(stderr, "FAIL anti-rut cap leaked reward %.5f\n", (double)r);
        free(mem);
        free(sim);
        return 1;
    }

    /* Bucket 2: stone >= 20 && ore >= 3. */
    if (tr_prog_sub_bucket(sim, &st) != 2) {
        fprintf(stderr, "FAIL expected sub_bucket 2, got %d\n",
                (int)tr_prog_sub_bucket(sim, &st));
        free(mem);
        free(sim);
        return 1;
    }

    /* Bucket 1 check with fresh state and workbench. */
    {
        tr_prog_state_t st1 = st;
        sim->players[0].inventory[21].stack = 10;
        sim->players[0].inventory[22].stack = 0;
        if (tr_prog_sub_bucket(sim, &st1) != 1) {
            fprintf(stderr, "FAIL expected sub_bucket 1, got %d\n",
                    (int)tr_prog_sub_bucket(sim, &st1));
            free(mem);
            free(sim);
            return 1;
        }
    }

    /* Test new milestones 10..19. */
    px = (int32_t)((sim->players[0].position.x + (float)sim->players[0].width * 0.5f) / 16.0f);
    py = (int32_t)((sim->players[0].position.y + (float)sim->players[0].height) / 16.0f);
    if (px >= 2 && py >= 2 && px + 2 < sim->ck->world.width && py + 2 < sim->ck->world.height) {
        size_t id_f = tr_tile_id(&sim->ck->world, px, py);
        size_t id_a = tr_tile_id(&sim->ck->world, px + 1, py);
        sim->ck->world.state[id_f].bits |= TR_STATE_ACTIVE;
        sim->ck->world.tile_type[id_f] = 17; /* Furnace */
        sim->ck->world.state[id_a].bits |= TR_STATE_ACTIVE;
        sim->ck->world.tile_type[id_a] = 16; /* Anvil */
    }
    sim->players[0].inventory[23].type = 22;   /* Iron Bar */
    sim->players[0].inventory[23].stack = 3;
    sim->players[0].inventory[24].type = 35;   /* Iron Anvil */
    sim->players[0].inventory[24].stack = 1;
    sim->players[0].inventory[25].type = 1;    /* Iron Pickaxe */
    sim->players[0].inventory[25].stack = 1;
    sim->players[0].inventory[26].type = 39;   /* Wooden Bow */
    sim->players[0].inventory[26].stack = 1;
    sim->players[0].armor_type[0] = 727;       /* Wood Helmet */
    sim->players[0].armor_stack[0] = 1;
    sim->players[0].stat_life_max = 120;       /* Life Crystal */
    sim->players[0].inventory[27].type = 43;   /* Suspicious Looking Eye */
    sim->players[0].inventory[27].stack = 1;
    st.boss_kills = 1;                         /* Boss Kill */

    if (tr_prog_sub_bucket(sim, &st) != 3) {
        fprintf(stderr, "FAIL expected sub_bucket 3, got %d\n",
                (int)tr_prog_sub_bucket(sim, &st));
        free(mem);
        free(sim);
        return 1;
    }

    r = tr_prog_reward(sim, &st, 1);
    {
        uint32_t req_new = TR_PROG_M_PLACE_FURNACE | TR_PROG_M_METAL_BAR
            | TR_PROG_M_CRAFT_ANVIL | TR_PROG_M_PLACE_ANVIL
            | TR_PROG_M_METAL_PICK | TR_PROG_M_CRAFT_BOW
            | TR_PROG_M_ARMOR_PIECE | TR_PROG_M_LIFE_CRYSTAL
            | TR_PROG_M_BOSS_SUMMON | TR_PROG_M_KILL_BOSS;
        /* 0.25x ladder: rungs 10..19 sum to 19.5. */
        if ((st.milestones & req_new) != req_new || r < 19.0f) {
            fprintf(stderr, "FAIL new milestones got=0x%05x want=0x%05x r=%.2f\n",
                    (unsigned)st.milestones, (unsigned)req_new, (double)r);
            free(mem);
            free(sim);
            return 1;
        }
    }

    /* Exploration novelty: at most 4 surface cells (+0.20), 64 in all.
     * Depth shaping is anchored at spawn_y once the bench is placed; pin
     * spawn_y to world_surface and mark the bench placed so the surface
     * rows earn no depth and the underground rows do. */
    {
        float surface_y = ((float)sim->world.world_surface - 30.0f) * 16.0f;
        float under_y = ((float)sim->world.world_surface + 30.0f) * 16.0f;
        int32_t depth_before;
        st.milestones |= TR_PROG_M_PLACE_BENCH;
        st.spawn_y = (int32_t)sim->world.world_surface;
        for (i = 0; i < 80; i++) {
            sim->players[0].position.x = (float)((100 + i * 8) * 16);
            sim->players[0].position.y = surface_y;
            (void)tr_prog_reward(sim, &st, 1);
        }
        if (st.explore_surface != 4 || st.explore_count != 4) {
            fprintf(stderr, "FAIL surface explore cap expected 4/4, got %d/%d\n",
                    (int)st.explore_surface, (int)st.explore_count);
            free(mem);
            free(sim);
            return 1;
        }
        depth_before = st.depth_buckets;
        for (i = 0; i < 80; i++) {
            sim->players[0].position.x = (float)((100 + i * 8) * 16);
            sim->players[0].position.y = under_y;
            r = tr_prog_reward(sim, &st, 1);
        }
        if (st.explore_count != 64) {
            fprintf(stderr, "FAIL explore_count expected 64, got %d\n", (int)st.explore_count);
            free(mem);
            free(sim);
            return 1;
        }
        /* Feet (position.y + 42 px) 32 tiles below spawn_y: 10 buckets. */
        if (depth_before != 0 || st.depth_buckets != 10) {
            fprintf(stderr, "FAIL depth buckets before=%d after=%d\n", (int)depth_before,
                    (int)st.depth_buckets);
            free(mem);
            free(sim);
            return 1;
        }
        /* Iron/Lead bar shaping: 3 -> 10 held, capped at 5, pays 2 x 0.35. */
        sim->players[0].inventory[23].stack = 10;
        r = tr_prog_reward(sim, &st, 1);
        if (r < 0.69f || r > 0.71f || st.prev_iron_bars != 10) {
            fprintf(stderr, "FAIL iron bar shaping r=%.4f prev_iron_bars=%d\n", (double)r,
                    (int)st.prev_iron_bars);
            free(mem);
            free(sim);
            return 1;
        }
    }

    printf("PASS milestones_and_shaping milestones=0x%05x explore=%d surface=%d depth=%d\n",
           (unsigned)st.milestones, (int)st.explore_count, (int)st.explore_surface,
           (int)st.depth_buckets);
    free(mem);
    free(sim);
    return 0;
}

/* Feet-anchored aim table, all-ore/bar totals, the 20 critic milestone bits
 * and the backpack-to-hotbar promotion of carried stations. */
static int test_abi_fixes(const char *scen)
{
    static const int8_t k_want[TR_PROG_AIM_COUNT][2] = {
        { 1, -1}, { 2, -1}, {-1, -1}, {-2, -1}, { 0,  0}, { 1,  0}, {-1,  0}, { 1, -2},
        {-1, -2}, { 2, -2}, {-2, -2}, { 0, -4}, { 1, -3}, {-1, -3}, { 3, -1}, {-3, -1}
    };
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    float obs[TR_PROG_OBS];
    float cobs[TR_PROG_CRITIC_OBS];
    int32_t act[TR_PROG_ACT] = {0, 0, 0, 0, 0, 0};
    char err[512];
    int fail = 0;
    int k;
    int furnace_slot = -1;

    for (k = 0; k < TR_PROG_AIM_COUNT; k++) {
        int32_t dx;
        int32_t dy;
        tr_prog_aim_offset(k, &dx, &dy);
        if (dx != k_want[k][0] || dy != k_want[k][1]) {
            fprintf(stderr, "FAIL aim %d = (%d,%d)\n", k, (int)dx, (int)dy);
            fail = 1;
        }
    }
    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 1000) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_abi_fixes load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }

    /* Hotbar 3..9 full of Dirt, a Furnace and Copper Ore / Tin Bars in the
     * backpack: one no-op step must swap the Furnace onto the hotbar. */
    for (k = 3; k < 10; k++) {
        tr_item_set_defaults(sim, &sim->players[0].inventory[k], 2);
        sim->players[0].inventory[k].stack = 5;
    }
    tr_item_set_defaults(sim, &sim->players[0].inventory[30], 33);
    sim->players[0].inventory[30].stack = 1;
    tr_item_set_defaults(sim, &sim->players[0].inventory[31], 12);
    sim->players[0].inventory[31].stack = 7;
    tr_item_set_defaults(sim, &sim->players[0].inventory[32], 703);
    sim->players[0].inventory[32].stack = 4;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_abi_fixes step: %s\n", sim->err);
        fail = 1;
    }
    for (k = 0; k < 10; k++) {
        if (sim->players[0].inventory[k].type == 33)
            furnace_slot = k;
    }
    if (furnace_slot < 3 || st.hotbar_swaps < 1) {
        fprintf(stderr, "FAIL backpack furnace not promoted (slot %d swaps %d)\n",
                furnace_slot, (int)st.hotbar_swaps);
        fail = 1;
    }
    tr_prog_observe_actor(sim, &st, obs);
    {
        int mat = TR_PROG_OBS_MAT;
        int hot = TR_PROG_OBS_HOTBAR;
        if (fabsf(obs[mat + 4] - 7.0f / 27.0f) > 1e-6f || fabsf(obs[mat + 5] - 4.0f / 14.0f) > 1e-6f) {
            fprintf(stderr, "FAIL ore/bar totals %.4f %.4f\n", (double)obs[mat + 4],
                    (double)obs[mat + 5]);
            fail = 1;
        }
        if (furnace_slot >= 0 && fabsf(obs[hot + 2 * furnace_slot] - 0.9f) > 1e-6f) {
            fprintf(stderr, "FAIL furnace hotbar category %.2f\n",
                    (double)obs[hot + 2 * furnace_slot]);
            fail = 1;
        }
    }
    st.milestones = (1u << TR_PROG_MILESTONE_COUNT) - 1u;
    tr_prog_observe_critic(sim, &st, cobs);
    for (k = 0; k < TR_PROG_MILESTONE_COUNT; k++) {
        if (cobs[12 + k] != 1.0f) {
            fprintf(stderr, "FAIL critic milestone bit %d\n", k);
            fail = 1;
        }
    }
    if (cobs[11] != 1.0f) {
        fprintf(stderr, "FAIL critic milestone fraction %.3f\n", (double)cobs[11]);
        fail = 1;
    }
    free(mem);
    free(sim);
    if (!fail)
        printf("PASS abi_fixes aim_table furnace_slot=%d ore_bar_totals critic_bits=20\n",
               furnace_slot);
    return fail;
}

static int tpa_set_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, int type)
{
    tr_world_t *w = &sim->ck->world;
    size_t id;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if (type < 0) {
        w->state[id].bits &= (uint8_t)~TR_STATE_ACTIVE;
    } else {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = (uint16_t)type;
    }
    return 1;
}

static int tpa_count(const tr_tick_player_t *p, int32_t type)
{
    int i;
    int n = 0;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].type == type && p->inventory[i].stack > 0)
            n += p->inventory[i].stack;
    }
    return n;
}

/* Explored-map memory (in-view only, dropped when the tile goes), the stall
 * clock, the armor recipe slot with equip-on-craft, the boss summon slot and
 * Life Crystal use. Tiles and items are set by hand (test setup only). */
static int test_mem_stall_armor(const char *scen)
{
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    float obs[TR_PROG_OBS];
    int32_t act[TR_PROG_ACT] = {0, 0, 0, 0, 0, 0};
    char err[512];
    tr_tick_player_t *p;
    int32_t tx;
    int32_t ty;
    int32_t px;
    int32_t fy;
    int fail = 0;
    int i;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 100000) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_mem_stall_armor load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }
    p = &sim->players[0];
    tx = (int32_t)((p->position.x + (float)p->width * 0.5f) / 16.0f);
    ty = (int32_t)((p->position.y + (float)p->height * 0.5f) / 16.0f);
    px = (int32_t)floorf((p->position.x + (float)p->width * 0.5f) / 16.0f);
    fy = (int32_t)floorf((p->position.y + (float)p->height) / 16.0f);

    /* Memory: an Anvil 40 tiles away is outside the 15x21 view and never
     * remembered; a Furnace 3 right / 2 down is remembered, then dropped
     * once its tile is gone. */
    tpa_set_tile(sim, tx + 40, ty, 16);
    tpa_set_tile(sim, tx + 3, ty + 2, 17);
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[TR_PROG_OBS_MEM + 3] != 0.03f || obs[TR_PROG_OBS_MEM + 4] != 0.02f
        || obs[TR_PROG_OBS_MEM + 5] != 1.0f || obs[TR_PROG_OBS_MEM + 8] != 0.0f
        || st.mem_valid[TR_PROG_MEM_ANVIL]) {
        fprintf(stderr, "FAIL memory furnace (%.3f %.3f %.1f) anvil valid %.1f/%d\n",
                (double)obs[TR_PROG_OBS_MEM + 3], (double)obs[TR_PROG_OBS_MEM + 4],
                (double)obs[TR_PROG_OBS_MEM + 5], (double)obs[TR_PROG_OBS_MEM + 8],
                (int)st.mem_valid[TR_PROG_MEM_ANVIL]);
        fail = 1;
    }
    tpa_set_tile(sim, tx + 3, ty + 2, -1);
    tpa_set_tile(sim, tx + 40, ty, -1);
    tr_prog_observe_actor(sim, &st, obs);
    if (st.mem_valid[TR_PROG_MEM_FURNACE] || obs[TR_PROG_OBS_MEM + 5] != 0.0f) {
        fprintf(stderr, "FAIL memory kept a mined furnace\n");
        fail = 1;
    }

    /* Iron/Lead: Lead ore 4 right / 1 down encodes 0.70 and fills both the
     * metal ore slot and the Iron/Lead slot [455..457]; a nearer Copper ore
     * 2 left / 3 down (13 vs 17 squared tiles) takes the metal ore slot
     * only. Mining the Lead drops the Iron/Lead slot. Held Iron ore and Lead
     * bars read at [453..454]; newly held Iron/Lead ore pays +0.05 each on
     * top of the generic +0.025 ore delta. */
    tpa_set_tile(sim, tx + 4, ty + 1, 167);
    tpa_set_tile(sim, tx - 2, ty + 3, 7);
    tr_item_set_defaults(sim, &p->inventory[21], 11); /* Iron Ore */
    p->inventory[21].stack = 4;
    tr_item_set_defaults(sim, &p->inventory[22], 704); /* Lead Bar */
    p->inventory[22].stack = 2;
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[(TR_PROG_GRID_H / 2 + 1) * TR_PROG_GRID_W + TR_PROG_GRID_W / 2 + 4]
            != TR_PROG_TILE_IRON_ORE
        || obs[(TR_PROG_GRID_H / 2 + 3) * TR_PROG_GRID_W + TR_PROG_GRID_W / 2 - 2]
            != TR_PROG_TILE_ORE
        || obs[TR_PROG_OBS_MEM + 9] != -0.02f || obs[TR_PROG_OBS_MEM + 10] != 0.03f
        || obs[TR_PROG_OBS_IRON] != 4.0f / 19.0f || obs[TR_PROG_OBS_IRON + 1] != 2.0f / 12.0f
        || obs[TR_PROG_OBS_IRON + 2] != 0.04f || obs[TR_PROG_OBS_IRON + 3] != 0.01f
        || obs[TR_PROG_OBS_IRON + 4] != 1.0f) {
        fprintf(stderr, "FAIL iron obs ore_mem (%.3f %.3f) iron (%.4f %.4f %.3f %.3f %.1f)\n",
                (double)obs[TR_PROG_OBS_MEM + 9], (double)obs[TR_PROG_OBS_MEM + 10],
                (double)obs[TR_PROG_OBS_IRON], (double)obs[TR_PROG_OBS_IRON + 1],
                (double)obs[TR_PROG_OBS_IRON + 2], (double)obs[TR_PROG_OBS_IRON + 3],
                (double)obs[TR_PROG_OBS_IRON + 4]);
        fail = 1;
    }
    tpa_set_tile(sim, tx + 4, ty + 1, -1);
    tr_prog_observe_actor(sim, &st, obs);
    if (st.mem_valid[TR_PROG_MEM_IRON] || obs[TR_PROG_OBS_IRON + 4] != 0.0f
        || !st.mem_valid[TR_PROG_MEM_ORE]) {
        fprintf(stderr, "FAIL iron memory kept mined lead (iron %d ore %d)\n",
                (int)st.mem_valid[TR_PROG_MEM_IRON], (int)st.mem_valid[TR_PROG_MEM_ORE]);
        fail = 1;
    }
    tpa_set_tile(sim, tx - 2, ty + 3, -1);
    (void)tr_prog_reward(sim, &st, 1); /* absorb the ore/bar milestones */
    (void)tr_prog_reward(sim, &st, 1);
    tr_item_set_defaults(sim, &p->inventory[23], 700); /* Lead Ore */
    p->inventory[23].stack = 3;
    {
        float r = tr_prog_reward(sim, &st, 1);
        if (fabsf(r - (3.0f * 0.025f + 3.0f * 0.05f)) > 1e-5f || st.prev_iron_ore != 7) {
            fprintf(stderr, "FAIL iron shaping reward %.4f prev_iron_ore %d\n", (double)r,
                    (int)st.prev_iron_ore);
            fail = 1;
        }
    }
    for (i = 21; i <= 23; i++) {
        p->inventory[i].type = 0;
        p->inventory[i].stack = 0;
    }
    tr_prog_observe_actor(sim, &st, obs);

    /* Stall clock: 8 ticks without a new milestone end the episode; a new
     * milestone restarts the window. */
    tr_prog_set_stall_ticks(&st, 8);
    (void)tr_prog_reward(sim, &st, 1);
    st.ticks_since_milestone = 0;
    for (i = 0; i < 7; i++)
        (void)tr_prog_reward(sim, &st, 1);
    if (tr_prog_done(sim, &st)) {
        fprintf(stderr, "FAIL stall fired after 7 of 8 ticks\n");
        fail = 1;
    }
    (void)tr_prog_reward(sim, &st, 1);
    if (!tr_prog_done(sim, &st)) {
        fprintf(stderr, "FAIL stall did not fire after 8 ticks\n");
        fail = 1;
    }
    tr_item_set_defaults(sim, &p->inventory[20], 9); /* Wood */
    p->inventory[20].stack = 30;
    (void)tr_prog_reward(sim, &st, 1);
    if (st.ticks_since_milestone != 0 || tr_prog_done(sim, &st)) {
        fprintf(stderr, "FAIL new milestone did not restart the stall window\n");
        fail = 1;
    }
    tr_prog_set_stall_ticks(&st, 0);

    /* Armor: a Work Bench in reach and 30 Wood craft a Wood Helmet, which
     * goes straight onto the empty head slot. */
    tpa_set_tile(sim, px + 1, fy - 1, 18);
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL armor setup step: %s\n", sim->err);
        fail = 1;
    }
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[TR_PROG_OBS_CRAFT_EXT] != 1.0f || obs[TR_PROG_OBS_CRAFT_EXT + 1] != 0.0f) {
        fprintf(stderr, "FAIL armor/summon craftable bits %.0f %.0f\n",
                (double)obs[TR_PROG_OBS_CRAFT_EXT], (double)obs[TR_PROG_OBS_CRAFT_EXT + 1]);
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_ARMOR;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL armor craft step: %s\n", sim->err);
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_NONE;
    (void)tr_prog_reward(sim, &st, 1);
    if (p->armor_type[0] != 727 || tpa_count(p, 727) != 0 || tpa_count(p, 9) != 10
        || st.armor_equips != 1 || !(st.milestones & TR_PROG_M_ARMOR_PIECE)) {
        fprintf(stderr, "FAIL armor head=%d carried=%d wood=%d equips=%d ms=0x%05x\n",
                (int)p->armor_type[0], tpa_count(p, 727), tpa_count(p, 9),
                (int)st.armor_equips, (unsigned)st.milestones);
        fail = 1;
    }
    /* The helmet covers the head: with 10 Wood nothing else is craftable. */
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[TR_PROG_OBS_CRAFT_EXT] != 0.0f) {
        fprintf(stderr, "FAIL armor bit still set with the head covered and 10 wood\n");
        fail = 1;
    }

    /* Boss summon: a Demon Altar in reach and 6 Lenses craft a Suspicious
     * Looking Eye. */
    tpa_set_tile(sim, px - 1, fy - 1, 26);
    tr_item_set_defaults(sim, &p->inventory[21], 38); /* Lens */
    p->inventory[21].stack = 6;
    act[5] = TR_PROG_CRAFT_SUMMON;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL summon craft step: %s\n", sim->err);
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_NONE;
    (void)tr_prog_reward(sim, &st, 1);
    if (tpa_count(p, 43) != 1 || !(st.milestones & TR_PROG_M_BOSS_SUMMON)) {
        fprintf(stderr, "FAIL summon eye=%d ms=0x%05x\n", tpa_count(p, 43),
                (unsigned)st.milestones);
        fail = 1;
    }

    /* Life Crystal: selected and used, +20 max life. */
    tr_item_set_defaults(sim, &p->inventory[5], 29);
    p->inventory[5].stack = 1;
    act[4] = 5;
    act[2] = TR_PROG_USE_LEFT;
    for (i = 0; i < 60 && tpa_count(p, 29) > 0; i++) {
        if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
            fprintf(stderr, "FAIL life crystal step: %s\n", sim->err);
            fail = 1;
            break;
        }
        (void)tr_prog_reward(sim, &st, 1);
    }
    if (p->stat_life_max != 120 || !(st.milestones & TR_PROG_M_LIFE_CRYSTAL)) {
        fprintf(stderr, "FAIL life crystal life_max=%d ms=0x%05x\n", (int)p->stat_life_max,
                (unsigned)st.milestones);
        fail = 1;
    }
    /* The armored, crystal-boosted player keeps ticking cleanly. */
    act[2] = TR_PROG_USE_NONE;
    for (i = 0; i < 120 && !fail; i++) {
        if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
            fprintf(stderr, "FAIL idle step after equip: %s\n", sim->err);
            fail = 1;
        }
    }
    if (!fail)
        printf("PASS mem_stall_armor memory=in-view-only stall=8 armor=727 equipped "
               "summon=43 life_max=%d ms=0x%05x\n", (int)p->stat_life_max,
               (unsigned)st.milestones);
    free(mem);
    free(sim);
    return fail;
}

/* Underground workbench shaping: after STONE_20, before CRAFT_FURNACE, feet
 * >= spawn_y + 16: +0.50 once for a held Work Bench, +1.25 once for a placed
 * one within 8 tiles, 0 on repeat and 0 above the depth line. Each reward is
 * compared against the same call on a copy with both flags already set. */
static int test_ug_bench(const char *scen)
{
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    tr_prog_state_t ref;
    char err[512];
    tr_tick_player_t *p;
    int32_t px;
    int32_t fy;
    float d[4];
    int fail = 0;
    int i;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 100000) != TR_TICK_OK || st.ug_bench_flags != 0) {
        fprintf(stderr, "FAIL test_ug_bench load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }
    p = &sim->players[0];
    px = (int32_t)floorf((p->position.x + (float)p->width * 0.5f) / 16.0f);
    fy = (int32_t)floorf((p->position.y + (float)p->height) / 16.0f);
    tr_item_set_defaults(sim, &p->inventory[30], 3); /* Stone */
    p->inventory[30].stack = 20;
    tr_item_set_defaults(sim, &p->inventory[31], 36); /* Work Bench */
    p->inventory[31].stack = 1;
    /* Absorb milestones and other one-time shaping with both flags set. */
    st.ug_bench_flags = 3u;
    for (i = 0; i < 3; i++)
        (void)tr_prog_reward(sim, &st, 1);
    st.ug_bench_flags = 0;

    /* Feet 15 tiles below the anchor: no bonus. */
    st.spawn_y = fy - 15;
    ref = st;
    ref.ug_bench_flags = 3u;
    d[0] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    /* 16 tiles: held bench pays +0.50 once. */
    st.spawn_y = fy - 16;
    ref = st;
    ref.ug_bench_flags = 3u;
    d[1] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    /* Placed bench 2 tiles right pays +1.25 once. */
    tpa_set_tile(sim, px + 2, fy - 1, 18);
    ref = st;
    ref.ug_bench_flags = 3u;
    d[2] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    /* Repeat: 0. */
    ref = st;
    d[3] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    tpa_set_tile(sim, px + 2, fy - 1, -1);

    if ((st.milestones & TR_PROG_M_STONE_20) == 0 || (st.milestones & TR_PROG_M_CRAFT_FURNACE) != 0
        || fabsf(d[0]) > 1e-5f || fabsf(d[1] - 0.50f) > 1e-5f || fabsf(d[2] - 1.25f) > 1e-5f
        || fabsf(d[3]) > 1e-5f || st.ug_bench_flags != 3u) {
        fprintf(stderr, "FAIL ug_bench d=%.4f %.4f %.4f %.4f flags=%u ms=0x%05x\n",
                (double)d[0], (double)d[1], (double)d[2], (double)d[3],
                (unsigned)st.ug_bench_flags, (unsigned)st.milestones);
        fail = 1;
    }
    if (!fail)
        printf("PASS ug_bench depth15=%.2f held=%.2f placed=%.2f repeat=%.2f flags=%u\n",
               (double)d[0], (double)d[1], (double)d[2], (double)d[3],
               (unsigned)st.ug_bench_flags);
    free(mem);
    free(sim);
    return fail;
}

/* Shaping v10: the wood cap at 50, the progressive craft-readiness subgoal
 * rewards and the one-time flat Furnace-room bonus (ug_bench_flags bit 2).
 * Each term is isolated as the reward difference against a copy of the
 * state that differs only in the term's own bookkeeping. Tiles and items
 * are set by hand (test setup only). */
static int test_shaping_v10(const char *scen)
{
    static const float k_want[5] = { 0.125f, 0.75f, 1.00f, 1.50f, 1.50f };
    static const char *k_names[5] = { "bench", "furnace", "bar", "anvil", "pick" };
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    tr_prog_state_t ref;
    int32_t act[TR_PROG_ACT] = {0, 0, 0, 0, 0, 0};
    char err[512];
    tr_tick_player_t *p;
    int32_t px;
    int32_t fy;
    float d;
    float room[4];
    float sub[5];
    float wood_d[3];
    int fail = 0;
    int i;
    int k;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 100000) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_shaping_v10 load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }
    p = &sim->players[0];
    px = (int32_t)floorf((p->position.x + (float)p->width * 0.5f) / 16.0f);
    fy = (int32_t)floorf((p->position.y + (float)p->height) / 16.0f);

    /* Wood cap 50: 30 -> 50 pays 20 x 0.0125, 49 -> 80 pays 1 x 0.0125,
     * 50 -> 80 pays nothing. */
    tr_item_set_defaults(sim, &p->inventory[20], 9); /* Wood */
    p->inventory[20].stack = 50;
    st.subgoals = 0x1Fu;
    st.ug_bench_flags = 7u;
    for (i = 0; i < 3; i++)
        (void)tr_prog_reward(sim, &st, 1); /* absorb milestones and one-time terms */
    st.prev_wood = 30;
    ref = st;
    ref.prev_wood = 50;
    wood_d[0] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    p->inventory[20].stack = 80;
    st.prev_wood = 49;
    ref = st;
    ref.prev_wood = 80;
    wood_d[1] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    st.prev_wood = 50;
    ref = st;
    ref.prev_wood = 80;
    wood_d[2] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
    if (fabsf(wood_d[0] - 0.25f) > 1e-5f || fabsf(wood_d[1] - 0.0125f) > 1e-5f
        || fabsf(wood_d[2]) > 1e-5f) {
        fprintf(stderr, "FAIL wood cap d=%.4f %.4f %.4f\n", (double)wood_d[0],
                (double)wood_d[1], (double)wood_d[2]);
        fail = 1;
    }

    /* Flat Furnace room: solid floor px-1..px+1 at fy, clear 3x2 above,
     * a carried Furnace: +0.75 once, 0 on repeat, 0 without a Furnace, 0
     * with no solid floor within dx -3..+3. */
    for (i = -1; i <= 1; i++) {
        tpa_set_tile(sim, px + i, fy, 1);
        tpa_set_tile(sim, px + i, fy - 1, -1);
        tpa_set_tile(sim, px + i, fy - 2, -1);
    }
    st.ug_bench_flags = 3u;
    ref = st;
    ref.ug_bench_flags = 7u;
    room[0] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1); /* no Furnace */
    tr_item_set_defaults(sim, &p->inventory[21], 33); /* Furnace */
    p->inventory[21].stack = 1;
    for (i = -3; i <= 3; i++)
        tpa_set_tile(sim, px + i, fy, -1);
    ref = st;
    ref.ug_bench_flags = 7u;
    room[1] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1); /* no floor */
    for (i = -1; i <= 1; i++)
        tpa_set_tile(sim, px + i, fy, 1);
    ref = st;
    ref.ug_bench_flags = 7u;
    room[2] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1); /* pays */
    ref = st;
    room[3] = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1); /* repeat */
    if (fabsf(room[0]) > 1e-5f || fabsf(room[1]) > 1e-5f || fabsf(room[2] - 0.75f) > 1e-5f
        || fabsf(room[3]) > 1e-5f || st.ug_bench_flags != 7u
        || (st.milestones & TR_PROG_M_PLACE_FURNACE)) {
        fprintf(stderr, "FAIL flat room d=%.4f %.4f %.4f %.4f flags=%u ms=0x%05x\n",
                (double)room[0], (double)room[1], (double)room[2], (double)room[3],
                (unsigned)st.ug_bench_flags, (unsigned)st.milestones);
        fail = 1;
    }

    /* Progressive subgoals: Work Bench, Furnace and Anvil tiles in reach
     * with wood, stone, torches, Iron Ore and Iron Bars carried make all
     * five slots craftable; each bit alone pays its own reward. */
    tpa_set_tile(sim, px + 1, fy - 1, 18);
    tpa_set_tile(sim, px - 1, fy - 1, 17);
    tpa_set_tile(sim, px + 2, fy - 1, 16);
    p->inventory[20].stack = 20;
    tr_item_set_defaults(sim, &p->inventory[22], 3); /* Stone */
    p->inventory[22].stack = 20;
    tr_item_set_defaults(sim, &p->inventory[23], 8); /* Torch */
    p->inventory[23].stack = 3;
    tr_item_set_defaults(sim, &p->inventory[24], 11); /* Iron Ore */
    p->inventory[24].stack = 3;
    tr_item_set_defaults(sim, &p->inventory[25], 22); /* Iron Bar */
    p->inventory[25].stack = 10;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL subgoal setup step: %s\n", sim->err);
        fail = 1;
    }
    st.subgoals = 0x1Fu;
    for (i = 0; i < 3; i++)
        (void)tr_prog_reward(sim, &st, 1);
    for (k = 0; k < 5; k++) {
        st.subgoals = 0x1Fu & ~(1u << k);
        ref = st;
        ref.subgoals = 0x1Fu;
        d = tr_prog_reward(sim, &st, 1) - tr_prog_reward(sim, &ref, 1);
        sub[k] = d;
        if (fabsf(d - k_want[k]) > 1e-5f || st.subgoals != 0x1Fu) {
            fprintf(stderr, "FAIL subgoal %s d=%.4f want %.4f subgoals=0x%x\n", k_names[k],
                    (double)d, (double)k_want[k], (unsigned)st.subgoals);
            fail = 1;
        }
    }
    if (!fail)
        printf("PASS shaping_v10 wood_cap50 d=%.4f %.4f %.4f room=%.2f %.2f %.2f %.2f "
               "subgoals=%.3f %.2f %.2f %.2f %.2f\n",
               (double)wood_d[0], (double)wood_d[1], (double)wood_d[2], (double)room[0],
               (double)room[1], (double)room[2], (double)room[3], (double)sub[0],
               (double)sub[1], (double)sub[2], (double)sub[3], (double)sub[4]);
    free(mem);
    free(sim);
    return fail;
}

/* C# 1.4.4.9 parity audit unit tests:
 *  - Lead/Tungsten/Platinum Pickaxes (3497/3491/3485, ItemID.cs:5147/5141/5135)
 *    real crafting, hotbar promotion, and milestone; rejects old Hammer IDs
 *    (3499/3493/3487) and Copper/Tin Pickaxes (3509/3503).
 *  - Bow milestone accepts IronBow (99) + all 8 ore bows and rejects
 *    LunarHamaxeSolar (3522, ItemID.cs:5172).
 *  - WoodGreaves (729, defense == 0, Item.cs:12356-12361) triggers armor
 *    milestone; vanity items do not trigger or block TR_PROG_CRAFT_ARMOR.
 *  - Real C# recipe yields/ingredients and Player.AdjTiles (Player.cs:29396)
 *    station box boundaries (dx in [-4, +4]).
 *  - Eater of Worlds (NPC.cs:59748-59761): single segment death is not a
 *    boss kill while another segment stays active; final segment is. */
static int test_parity_audit(const char *scen)
{
    static const int32_t k_metal_picks[] = { 1, 3497, 3515, 3491, 3521, 3485, 103, 798 };
    static const int32_t k_non_metal_picks[] = { 3499, 3493, 3487, 3509, 3503 };
    static const int32_t k_bows[] = { 39, 3504, 3498, 99, 3492, 3510, 3486, 3516, 3480 };
    static const struct {
        int32_t bar_id;
        int32_t wood_need;
        int32_t pick_id;
        const char *name;
    } k_alt_picks[3] = {
        { 704, 3, 3497, "LeadPickaxe" },
        { 705, 4, 3491, "TungstenPickaxe" },
        { 706, 4, 3485, "PlatinumPickaxe" }
    };
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    float obs[TR_PROG_OBS];
    int32_t act[TR_PROG_ACT] = {0, 0, 0, 0, 0, 0};
    char err[512];
    tr_tick_player_t *p;
    int32_t px;
    int32_t fy;
    int fail = 0;
    size_t k;
    int i;

    if (!mem || !sim) {
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, TPA_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    if (tr_tick_checkpoint_load(scen, &arena, &ck, err, sizeof(err)) != TR_CK_OK
        || tr_tick_sim_load(sim, &ck) != TR_TICK_OK
        || tr_prog_setup(sim, &ck, &st, 100000) != TR_TICK_OK) {
        fprintf(stderr, "FAIL test_parity_audit load %s\n", scen);
        free(mem);
        free(sim);
        return 1;
    }
    p = &sim->players[0];
    px = (int32_t)((p->position.x + (float)(p->width / 2)) / 16.0f);
    fy = (int32_t)((p->position.y + (float)p->height) / 16.0f);

    /* Clear backpack slots 10..49 and station neighborhood for clean checks. */
    for (i = 10; i < 50; i++)
        tr_item_construct_new(&p->inventory[i]);
    for (i = -6; i <= 6; i++) {
        tpa_set_tile(sim, px + i, fy - 1, -1);
        tpa_set_tile(sim, px + i, fy - 2, -1);
    }

    /* 1. Pickaxe milestone: reject old Hammer IDs and Copper/Tin picks; accept
     *    all 8 real metal/evil pickaxes. */
    for (k = 0; k < sizeof(k_non_metal_picks) / sizeof(k_non_metal_picks[0]); k++) {
        tr_prog_state_t s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], k_non_metal_picks[k]);
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (s.milestones & TR_PROG_M_METAL_PICK) {
            fprintf(stderr, "FAIL non-metal pick %d triggered METAL_PICK\n",
                    (int)k_non_metal_picks[k]);
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);
    }
    for (k = 0; k < sizeof(k_metal_picks) / sizeof(k_metal_picks[0]); k++) {
        tr_prog_state_t s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], k_metal_picks[k]);
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (!(s.milestones & TR_PROG_M_METAL_PICK)) {
            fprintf(stderr, "FAIL metal pick %d missed METAL_PICK\n",
                    (int)k_metal_picks[k]);
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);
    }

    /* 2. Real Lead/Tungsten/Platinum Pickaxe crafting at Anvil (tile 16), plus
     *    regression guard: 8 Tin Bars + 3 Wood at Anvil makes TinHammer (3499)
     *    available, which MUST NOT enable TR_PROG_CRAFT_METAL_PICK. */
    tpa_set_tile(sim, px + 1, fy - 1, 16); /* Anvil */
    tr_item_set_defaults(sim, &p->inventory[20], 703); /* Tin Bar */
    p->inventory[20].stack = 8;
    tr_item_set_defaults(sim, &p->inventory[21], 9);   /* Wood */
    p->inventory[21].stack = 3;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL tin hammer guard step: %s\n", sim->err);
        fail = 1;
    }
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[TR_PROG_OBS_CRAFT + TR_PROG_CRAFT_METAL_PICK - 1] != 0.0f) {
        fprintf(stderr, "FAIL TinHammer ingredients enabled CRAFT_METAL_PICK\n");
        fail = 1;
    }
    tr_item_construct_new(&p->inventory[20]);
    tr_item_construct_new(&p->inventory[21]);

    for (k = 0; k < 3; k++) {
        int hot_found = 0;
        st.milestones = 0;
        for (i = 3; i < 10; i++) {
            tr_item_set_defaults(sim, &p->inventory[i], 2); /* fill hotbar 3..9 with Dirt */
            p->inventory[i].stack = 5;
        }
        tr_item_set_defaults(sim, &p->inventory[20], k_alt_picks[k].bar_id);
        p->inventory[20].stack = 10;
        tr_item_set_defaults(sim, &p->inventory[21], 9); /* Wood */
        p->inventory[21].stack = k_alt_picks[k].wood_need;
        act[5] = TR_PROG_CRAFT_METAL_PICK;
        if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
            fprintf(stderr, "FAIL craft %s: %s\n", k_alt_picks[k].name, sim->err);
            fail = 1;
        }
        act[5] = TR_PROG_CRAFT_NONE;
        (void)tr_prog_reward(sim, &st, 0);
        for (i = 0; i < 10; i++) {
            if (p->inventory[i].type == k_alt_picks[k].pick_id && p->inventory[i].stack > 0)
                hot_found = 1;
        }
        if (st.last_craft_item != k_alt_picks[k].pick_id
            || tpa_count(p, k_alt_picks[k].pick_id) != 1
            || tpa_count(p, k_alt_picks[k].bar_id) != 0
            || tpa_count(p, 9) != 0
            || !(st.milestones & TR_PROG_M_METAL_PICK)
            || !hot_found) {
            fprintf(stderr, "FAIL craft %s last=%d count=%d bars=%d wood=%d ms=0x%05x hot=%d\n",
                    k_alt_picks[k].name, (int)st.last_craft_item,
                    tpa_count(p, k_alt_picks[k].pick_id),
                    tpa_count(p, k_alt_picks[k].bar_id), tpa_count(p, 9),
                    (unsigned)st.milestones, hot_found);
            fail = 1;
        }
        for (i = 3; i < 50; i++)
            tr_item_construct_new(&p->inventory[i]);
    }
    tpa_set_tile(sim, px + 1, fy - 1, -1);

    /* 3. Bow milestone: IronBow (99) and all ore bows pass; LunarHamaxeSolar
     *    (3522, old bogus ID) does not. */
    {
        tr_prog_state_t s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], 3522); /* LunarHamaxeSolar */
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (s.milestones & TR_PROG_M_CRAFT_BOW) {
            fprintf(stderr, "FAIL LunarHamaxeSolar (3522) triggered CRAFT_BOW\n");
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);
    }
    for (k = 0; k < sizeof(k_bows) / sizeof(k_bows[0]); k++) {
        tr_prog_state_t s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], k_bows[k]);
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (!(s.milestones & TR_PROG_M_CRAFT_BOW)) {
            fprintf(stderr, "FAIL bow %d missed CRAFT_BOW\n", (int)k_bows[k]);
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);
    }

    /* 4. Armor: WoodGreaves (729, defense == 0, Item.cs:12356) triggers
     *    ARMOR_PIECE; vanity hat (MimeMask 322, ItemID.cs:1972, vanity=1)
     *    neither triggers ARMOR_PIECE nor blocks crafting WoodHelmet (727). */
    {
        tr_prog_state_t s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], 729); /* WoodGreaves */
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (p->inventory[20].defense != 0 || !(s.milestones & TR_PROG_M_ARMOR_PIECE)) {
            fprintf(stderr, "FAIL WoodGreaves (729) def=%d ms=0x%05x\n",
                    (int)p->inventory[20].defense, (unsigned)s.milestones);
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);

        s = st;
        s.milestones = 0;
        s.last_craft_item = 0;
        tr_item_set_defaults(sim, &p->inventory[20], 322); /* MimeMask, vanity=1 */
        p->inventory[20].stack = 1;
        (void)tr_prog_reward(sim, &s, 0);
        if (!p->inventory[20].vanity || (s.milestones & TR_PROG_M_ARMOR_PIECE)) {
            fprintf(stderr, "FAIL vanity MimeMask (322) vanity=%d ms=0x%05x\n",
                    (int)p->inventory[20].vanity, (unsigned)s.milestones);
            fail = 1;
        }
        /* With vanity hat carried, 20 Wood + Work Bench still crafts WoodHelmet. */
        tpa_set_tile(sim, px + 1, fy - 1, 18);
        tr_item_set_defaults(sim, &p->inventory[21], 9);
        p->inventory[21].stack = 20;
        if (tr_prog_step(sim, &st, act) != TR_TICK_OK)
            fail = 1;
        tr_prog_observe_actor(sim, &st, obs);
        if (obs[TR_PROG_OBS_CRAFT_EXT] != 1.0f) {
            fprintf(stderr, "FAIL vanity hat blocked TR_PROG_CRAFT_ARMOR\n");
            fail = 1;
        }
        tr_item_construct_new(&p->inventory[20]);
        tr_item_construct_new(&p->inventory[21]);
        tpa_set_tile(sim, px + 1, fy - 1, -1);
    }

    /* 5. Real C# recipes & Player.AdjTiles boundary (dx in [-4, +4]):
     *    Torch (1 Gel + 1 Wood -> 3), Platform (1 Wood -> 2),
     *    Furnace (20 Stone + 4 Wood + 3 Torch -> 1 at Work Bench: fails at
     *    dx=+5, succeeds at dx=+4), Arrow (1 Wood + 1 Stone -> 25 at WB),
     *    Lead Bar (3 Lead Ore -> 1 at Furnace), Platinum Bar (4 Ore -> 1),
     *    Lead Anvil (5 Lead Bar -> 1 at WB). */
    tr_item_set_defaults(sim, &p->inventory[20], 23); /* Gel */
    p->inventory[20].stack = 1;
    tr_item_set_defaults(sim, &p->inventory[21], 9);  /* Wood */
    p->inventory[21].stack = 7;
    tr_item_set_defaults(sim, &p->inventory[22], 3);  /* Stone */
    p->inventory[22].stack = 21;
    act[5] = TR_PROG_CRAFT_TORCH;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 8) != 3
        || tpa_count(p, 23) != 0 || tpa_count(p, 9) != 6) {
        fprintf(stderr, "FAIL Torch recipe torch=%d gel=%d wood=%d\n",
                tpa_count(p, 8), tpa_count(p, 23), tpa_count(p, 9));
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_PLATFORM;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 94) != 2
        || tpa_count(p, 9) != 5) {
        fprintf(stderr, "FAIL Platform recipe plat=%d wood=%d\n",
                tpa_count(p, 94), tpa_count(p, 9));
        fail = 1;
    }
    /* Work Bench at dx=+5 is outside Player.AdjTiles (Player.cs:29398, num=4). */
    act[5] = TR_PROG_CRAFT_NONE;
    tpa_set_tile(sim, px + 5, fy - 1, 18);
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK)
        fail = 1;
    tr_prog_observe_actor(sim, &st, obs);
    if (obs[TR_PROG_OBS_CRAFT + TR_PROG_CRAFT_FURNACE - 1] != 0.0f) {
        fprintf(stderr, "FAIL Furnace craftable with Work Bench at dx=+5\n");
        fail = 1;
    }
    /* Move Work Bench to dx=+4 (inside AdjTiles): Furnace and Arrow craftable. */
    tpa_set_tile(sim, px + 5, fy - 1, -1);
    tpa_set_tile(sim, px + 4, fy - 1, 18);
    act[5] = TR_PROG_CRAFT_FURNACE;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 33) != 1
        || tpa_count(p, 3) != 1 || tpa_count(p, 9) != 1 || tpa_count(p, 8) != 0) {
        fprintf(stderr, "FAIL Furnace recipe furnace=%d stone=%d wood=%d torch=%d\n",
                tpa_count(p, 33), tpa_count(p, 3), tpa_count(p, 9), tpa_count(p, 8));
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_WOOD_ARROW;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 40) != 25
        || tpa_count(p, 3) != 0 || tpa_count(p, 9) != 0) {
        fprintf(stderr, "FAIL Arrow recipe arrow=%d stone=%d wood=%d\n",
                tpa_count(p, 40), tpa_count(p, 3), tpa_count(p, 9));
        fail = 1;
    }
    /* Bars at Furnace (3 Lead Ore -> 1 Lead Bar; 4 Platinum Ore -> 1 Plat Bar),
     * then 5 Lead Bars -> 1 Lead Anvil at Work Bench. */
    tpa_set_tile(sim, px - 1, fy - 1, 17);
    tr_item_set_defaults(sim, &p->inventory[20], 700); /* Lead Ore */
    p->inventory[20].stack = 3;
    tr_item_set_defaults(sim, &p->inventory[21], 702); /* Platinum Ore */
    p->inventory[21].stack = 4;
    act[5] = TR_PROG_CRAFT_METAL_BAR;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 704) != 1
        || tpa_count(p, 700) != 0) {
        fprintf(stderr, "FAIL Lead Bar recipe bars=%d ore=%d\n",
                tpa_count(p, 704), tpa_count(p, 700));
        fail = 1;
    }
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 706) != 1
        || tpa_count(p, 702) != 0) {
        fprintf(stderr, "FAIL Platinum Bar recipe bars=%d ore=%d\n",
                tpa_count(p, 706), tpa_count(p, 702));
        fail = 1;
    }
    tr_item_set_defaults(sim, &p->inventory[20], 704); /* 5 Lead Bars total */
    p->inventory[20].stack = 4;
    act[5] = TR_PROG_CRAFT_ANVIL;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK || tpa_count(p, 716) != 1
        || tpa_count(p, 704) != 0) {
        fprintf(stderr, "FAIL Lead Anvil recipe anvil=%d bars=%d\n",
                tpa_count(p, 716), tpa_count(p, 704));
        fail = 1;
    }
    act[5] = TR_PROG_CRAFT_NONE;
    tpa_set_tile(sim, px + 4, fy - 1, -1);
    tpa_set_tile(sim, px - 1, fy - 1, -1);

    /* 6. Eater of Worlds boss kill rule (NPC.cs:59748-59761): killing 1 of 2
     *    active EoW segments is NOT a boss kill; killing the final one is. */
    if (sim->npc_count < 2)
        sim->npc_count = 2;
    for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        sim->npcs[i].active = 0;
        st.npc_live[i] = 0;
    }
    st.kills = 0;
    st.boss_kills = 0;
    st.milestones = 0;
    /* Slot 0 dies this tick while slot 1 stays active (real EoW Head 13,
     * ai_style 6 with ai[0]=1 so it does not spawn a full chain). */
    memset(&sim->npcs[0], 0, sizeof(sim->npcs[0]));
    sim->npcs[0].who_am_i = 0;
    sim->npcs[0].active = 0;
    sim->npcs[0].type = 14;
    sim->npcs[0].net_id = 14;
    sim->npcs[0].life = 0;
    sim->npcs[0].life_max = 150;
    sim->npcs[0].width = 22;
    sim->npcs[0].height = 22;
    sim->npcs[0].ai_style = 6;
    st.npc_live[0] = 1;
    st.npc_life[0] = 50;
    st.npc_type[0] = 14;
    st.npc_boss[0] = 0;

    memset(&sim->npcs[1], 0, sizeof(sim->npcs[1]));
    sim->npcs[1].who_am_i = 1;
    sim->npcs[1].active = 1;
    sim->npcs[1].type = 13;
    sim->npcs[1].net_id = 13;
    sim->npcs[1].life = 65;
    sim->npcs[1].life_max = 65;
    sim->npcs[1].width = 22;
    sim->npcs[1].height = 22;
    sim->npcs[1].ai_style = 6;
    sim->npcs[1].ai[0] = 1.0f;
    sim->npcs[1].ai[1] = 1.0f;
    sim->npcs[1].ai[3] = 1.0f;
    sim->npcs[1].no_gravity = 1;
    sim->npcs[1].no_tile_collide = 1;
    sim->npcs[1].behind_tiles = 1;
    sim->npcs[1].time_left = 750;
    sim->npcs[1].position = p->position;
    sim->npcs[1].position.x += 400.0f;
    st.npc_live[1] = 1;
    st.npc_life[1] = 65;
    st.npc_type[1] = 13;
    st.npc_boss[1] = 0;

    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL EoW partial step: %s\n", sim->err);
        fail = 1;
    }
    (void)tr_prog_reward(sim, &st, 0);
    if (st.kills != 1 || st.boss_kills != 0 || (st.milestones & TR_PROG_M_KILL_BOSS)) {
        fprintf(stderr, "FAIL EoW partial kill kills=%d boss_kills=%d ms=0x%05x\n",
                (int)st.kills, (int)st.boss_kills, (unsigned)st.milestones);
        fail = 1;
    }
    /* Now kill the final remaining EoW segment (slot 1). */
    sim->npcs[1].active = 0;
    sim->npcs[1].life = 0;
    if (tr_prog_step(sim, &st, act) != TR_TICK_OK) {
        fprintf(stderr, "FAIL EoW final step: %s\n", sim->err);
        fail = 1;
    }
    (void)tr_prog_reward(sim, &st, 0);
    if (st.kills != 2 || st.boss_kills != 1 || !(st.milestones & TR_PROG_M_KILL_BOSS)) {
        fprintf(stderr, "FAIL EoW final kill kills=%d boss_kills=%d ms=0x%05x\n",
                (int)st.kills, (int)st.boss_kills, (unsigned)st.milestones);
        fail = 1;
    }

    if (!fail)
        printf("PASS parity_audit alt_picks=3497/3491/3485 bow=99 wood_greaves=729 "
               "adj_tiles=4 eow_boss=final_only\n");
    free(mem);
    free(sim);
    return fail;
}

#define REQ_FURNACE (TR_PROG_M_CRAFT_FURNACE | TR_PROG_M_PLACE_FURNACE | TR_PROG_M_METAL_BAR)
#define REQ_BASE (req_early | REQ_FURNACE)
#define REQ_S2 (req_early | REQ_FURNACE)

int main(int argc, char **argv)
{
    const char *base_scen = LUMINITE_ROOT "/out/golden/golden/scen/base-v2/scenario";
    const char *s2_scen = LUMINITE_ROOT "/out/progression-check/s2/scenario";
    int max_ticks = 24000; /* teacher pacing scales with it (6,000 steps) */
    const uint32_t req_early = TR_PROG_M_WOOD_1 | TR_PROG_M_WOOD_10 | TR_PROG_M_CRAFT_BENCH
        | TR_PROG_M_PLACE_BENCH | TR_PROG_M_STONE_20;
    run_receipt_t r_base1, r_base2, r_s2;
    int i;

    for (i = 1; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--base") == 0)
            base_scen = argv[i + 1];
        else if (strcmp(argv[i], "--s2") == 0)
            s2_scen = argv[i + 1];
        else if (strcmp(argv[i], "--max-ticks") == 0)
            max_ticks = atoi(argv[i + 1]);
    }

    if (!dir_exists(base_scen)) {
        fprintf(stderr, "FAIL missing base-v2 scenario: %s\n", base_scen);
        return 2;
    }
    if (!dir_exists(s2_scen)) {
        char cmd[4096];
        int rc;
        snprintf(cmd, sizeof(cmd),
                 "mkdir -p %s/out/progression-check && "
                 "%s/out/hellstone/worldgen_scen --template %s --seed 2 --out %s/out/progression-check/s2 >/dev/null",
                 LUMINITE_ROOT, LUMINITE_ROOT, base_scen, LUMINITE_ROOT);
        rc = system(cmd);
        if (rc != 0 || !dir_exists(s2_scen)) {
            fprintf(stderr, "FAIL could not generate s2 scenario at %s\n", s2_scen);
            return 2;
        }
    }

    if (test_abi_fixes(base_scen) != 0)
        return 1;
    if (test_mem_stall_armor(base_scen) != 0)
        return 1;
    if (test_ug_bench(base_scen) != 0)
        return 1;
    if (test_shaping_v10(base_scen) != 0)
        return 1;
    if (test_parity_audit(base_scen) != 0)
        return 1;
    if (run_teacher(base_scen, max_ticks, REQ_BASE, &r_base1) != 0)
        return 1;
    if (run_teacher(base_scen, max_ticks, REQ_BASE, &r_base2) != 0)
        return 1;
    if (r_base1.ticks != r_base2.ticks || r_base1.milestones != r_base2.milestones
        || r_base1.obs_checksum != r_base2.obs_checksum
        || r_base1.critic_checksum != r_base2.critic_checksum) {
        fprintf(stderr, "FAIL non-deterministic rerun on base-v2\n");
        return 1;
    }
    printf("PASS determinism base-v2 ticks=%d milestones=0x%05x\n",
           (int)r_base1.ticks, (unsigned)r_base1.milestones);

    if (run_teacher(s2_scen, max_ticks, REQ_S2, &r_s2) != 0)
        return 1;
    if (test_milestones_and_shaping(base_scen) != 0)
        return 1;
    printf("PASS test_prog_actions base-v2 + seed2 + milestones\n");
    return 0;
}
