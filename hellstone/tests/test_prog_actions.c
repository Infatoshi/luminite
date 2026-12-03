/*
 * test_prog_actions: non-teleporting, 100% legal-action scripted teacher
 * proving early Terraria progression (walk -> chop wood -> craft Work Bench ->
 * place Work Bench -> mine stone) through prog_env on BOTH base-v2 and
 * generated seed 2, with 0 UNIMPLEMENTED errors and 100% deterministic reruns.
 */
#define _POSIX_C_SOURCE 200809L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/prog_env.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#define TPA_ARENA ((size_t)3 * 1024 * 1024 * 1024)

#ifndef LUMINITE_ROOT
#define LUMINITE_ROOT "."
#endif

static float grid_at(const float obs[TR_PROG_OBS], int dx, int dy)
{
    int gx = TR_PROG_GRID_W / 2 + dx;
    int gy = TR_PROG_GRID_H / 2 + dy;
    if (gx < 0 || gx >= TR_PROG_GRID_W || gy < 0 || gy >= TR_PROG_GRID_H)
        return 1.0f;
    return obs[gy * TR_PROG_GRID_W + gx];
}

static int is_solid_obs(float v)
{
    return v >= 0.59f; /* ore (0.6), workstation (0.8), solid (1.0) */
}

static int is_tree_obs(float v)
{
    return v > 0.35f && v < 0.45f; /* 0.4 */
}

static int is_bench_obs(float v)
{
    return v > 0.75f && v < 0.85f; /* 0.8 */
}

static int is_ore_obs(float v)
{
    return v > 0.55f && v < 0.65f; /* 0.6 */
}

/* Pick closest discrete aim index (0..7 close 2.0t, 8..15 medium 4.5t) for (dx, dy) in tiles. */
static int aim_for_delta(int dx, int dy)
{
    static const float k_dirs[8][2] = {
        {1.0f, 0.0f}, {0.70710678f, 0.70710678f}, {0.0f, 1.0f},
        {-0.70710678f, 0.70710678f}, {-1.0f, 0.0f}, {-0.70710678f, -0.70710678f},
        {0.0f, -1.0f}, {0.70710678f, -0.70710678f}
    };
    float fx = (float)dx;
    float fy = (float)dy;
    float dist = sqrtf(fx * fx + fy * fy);
    int best_dir = 0;
    float best_dot = -1e9f;
    int k;
    int ring;

    if (dist < 0.01f)
        return 2; /* down */
    fx /= dist;
    fy /= dist;
    for (k = 0; k < 8; k++) {
        float dot = fx * k_dirs[k][0] + fy * k_dirs[k][1];
        if (dot > best_dot) {
            best_dot = dot;
            best_dir = k;
        }
    }
    ring = (dist > 3.2f) ? 8 : 0;
    return ring + best_dir;
}

static int find_hotbar_category(const float obs[TR_PROG_OBS], float target_cat)
{
    int base = TR_PROG_GRID_CELLS + TR_PROG_PLAYER_STATE
        + TR_PROG_NPCS * TR_PROG_NPC_FEAT
        + TR_PROG_ITEMS * TR_PROG_ITEM_FEAT;
    int k;
    for (k = 0; k < TR_PROG_HOTBAR; k++) {
        float cat = obs[base + k * TR_PROG_HOTBAR_FEAT];
        float stk = obs[base + k * TR_PROG_HOTBAR_FEAT + 1];
        if (stk > 0.0f && fabsf(cat - target_cat) < 0.05f)
            return k;
    }
    return -1;
}

static float craftable_bit(const float obs[TR_PROG_OBS], int recipe_slot)
{
    int base = TR_PROG_OBS - TR_PROG_CRAFT_COUNT;
    if (recipe_slot < 1 || recipe_slot > TR_PROG_CRAFT_COUNT)
        return 0.0f;
    return obs[base + (recipe_slot - 1)];
}

typedef struct {
    uint32_t milestones;
    int32_t ticks;
    float total_reward;
    float obs_checksum;
    float critic_checksum;
} run_receipt_t;

static int run_teacher(const char *scen, int max_ticks, run_receipt_t *out)
{
    void *mem = malloc(TPA_ARENA);
    tr_tick_sim_t *sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_prog_state_t st;
    float obs[TR_PROG_OBS];
    float cobs[TR_PROG_CRITIC_OBS];
    char err[512];
    int rc;
    int phase = 0; /* 0=chop, 1=craft_wb, 2=place_wb, 3=mine_stone, 4=done */
    int walk_dir = TR_PROG_MOVE_RIGHT;
    int sweep_ticks = 0;
    int stuck_ticks = 0;
    int chop_ticks = 0;
    int skip_ticks = 0;
    int no_stone_ticks = 0;
    int tunnel_ticks = 0;
    int tunnel_dir = 1;
    float last_x = 0.0f;
    float max_y = 0.0f;
    float last_wood = 0.0f;
    float last_stone = 0.0f;
    int32_t t;
    float total_rew = 0.0f;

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

    last_x = sim->players[0].position.x;

    for (t = 0; t < max_ticks && phase < 4; t++) {
        int32_t act[TR_PROG_ACT] = {0, 0, 0, 0, 0, 0};
        int axe_slot;
        int pick_slot;
        int wb_slot;
        int sword_slot;

        tr_prog_observe_actor(sim, obs);
        tr_prog_observe_critic(sim, &st, cobs);

        axe_slot = find_hotbar_category(obs, 0.3f);
        pick_slot = find_hotbar_category(obs, 0.2f);
        wb_slot = find_hotbar_category(obs, 0.8f);
        sword_slot = find_hotbar_category(obs, 0.1f);

        if (fabsf(sim->players[0].position.x - last_x) < 0.05f)
            stuck_ticks++;
        else
            stuck_ticks = 0;
        last_x = sim->players[0].position.x;

        if (phase == 0) {
            /* Phase 0: walk to nearest tree, chop wood, collect drops until M_WOOD_10. */
            float cur_wood = cobs[30] * 50.0f;
            if (cur_wood > last_wood + 0.5f) {
                chop_ticks = 0;
                last_wood = cur_wood;
            }
            if (st.milestones & TR_PROG_M_WOOD_10) {
                phase = 1;
            } else if (sweep_ticks > 0) {
                /* Sweep back and forth to grab dropped wood items. */
                act[0] = ((sweep_ticks / 25) % 2 == 0) ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
                act[1] = (stuck_ticks > 20) ? TR_PROG_VERT_JUMP : TR_PROG_VERT_NONE;
                act[4] = axe_slot >= 0 ? axe_slot : 0;
                sweep_ticks--;
            } else if (skip_ticks > 0) {
                int fdx = (walk_dir == TR_PROG_MOVE_RIGHT) ? 1 : -1;
                act[0] = walk_dir;
                if (is_solid_obs(grid_at(obs, fdx, 1))
                    || is_solid_obs(grid_at(obs, fdx, 0))
                    || stuck_ticks > 15) {
                    act[1] = TR_PROG_VERT_JUMP;
                }
                skip_ticks--;
            } else {
                /* Look for a tree trunk in the 15x21 local grid, preferring torso/feet level (dy in [-1..1]). */
                int best_dx = 0;
                int best_dy = 0;
                int best_score = 9999;
                int dx;
                int dy;
                for (dy = -2; dy <= 2; dy++) {
                    for (dx = -9; dx <= 9; dx++) {
                        if (is_tree_obs(grid_at(obs, dx, dy))) {
                            int score = dx * dx + dy * dy * 4;
                            if (score < best_score) {
                                best_score = score;
                                best_dx = dx;
                                best_dy = dy;
                            }
                        }
                    }
                }
                if (best_score < 9999) {
                    if (best_dx > 2) {
                        act[0] = TR_PROG_MOVE_RIGHT;
                        walk_dir = TR_PROG_MOVE_RIGHT;
                        chop_ticks = 0;
                    } else if (best_dx < -2) {
                        act[0] = TR_PROG_MOVE_LEFT;
                        walk_dir = TR_PROG_MOVE_LEFT;
                        chop_ticks = 0;
                    } else {
                        /* Within chopping range! */
                        act[4] = axe_slot >= 0 ? axe_slot : 0;
                        act[3] = aim_for_delta(best_dx, best_dy);
                        act[2] = TR_PROG_USE_LEFT;
                        chop_ticks++;
                        if (chop_ticks > 350) {
                            skip_ticks = 140;
                            chop_ticks = 0;
                        } else if (t % 90 == 89) {
                            sweep_ticks = 70;
                        }
                    }
                    if (act[0] != 0) {
                        int fdx = (act[0] == TR_PROG_MOVE_RIGHT) ? 1 : -1;
                        if (is_solid_obs(grid_at(obs, fdx, 1))
                            || is_solid_obs(grid_at(obs, fdx, 0))
                            || stuck_ticks > 15) {
                            act[1] = TR_PROG_VERT_JUMP;
                        }
                    }
                } else {
                    /* Explore along the surface. */
                    int fdx = (walk_dir == TR_PROG_MOVE_RIGHT) ? 1 : -1;
                    act[0] = walk_dir;
                    if (is_solid_obs(grid_at(obs, fdx, 1))
                        || is_solid_obs(grid_at(obs, fdx, 0))
                        || stuck_ticks > 15) {
                        act[1] = TR_PROG_VERT_JUMP;
                    }
                    /* If stuck for too long even with jumping, flip direction or dig ahead. */
                    if (stuck_ticks > 80) {
                        if (pick_slot >= 0) {
                            act[4] = pick_slot;
                            act[3] = aim_for_delta(fdx * 2, 0);
                            act[2] = TR_PROG_USE_LEFT;
                        }
                        if (stuck_ticks > 160) {
                            walk_dir = (walk_dir == TR_PROG_MOVE_RIGHT)
                                ? TR_PROG_MOVE_LEFT : TR_PROG_MOVE_RIGHT;
                            stuck_ticks = 0;
                        }
                    }
                }
            }
        } else if (phase == 1) {
            /* Phase 1: craft Work Bench using discrete recipe action. */
            if (st.milestones & TR_PROG_M_CRAFT_BENCH) {
                phase = 2;
            } else if (craftable_bit(obs, TR_PROG_CRAFT_WORKBENCH) > 0.5f) {
                act[5] = TR_PROG_CRAFT_WORKBENCH;
            } else {
                /* Wait/sweep a few ticks if wood drop is still being picked up. */
                act[0] = (t % 30 < 15) ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
            }
        } else if (phase == 2) {
            /* Phase 2: place Work Bench on flat ground. */
            if (st.milestones & TR_PROG_M_PLACE_BENCH) {
                phase = 3;
            } else if (wb_slot >= 0) {
                /* Check if 2 tiles to the right (dx=2,3 at dy=1) or left (dx=-3,-2 at dy=1) are flat. */
                int r_ok = !is_solid_obs(grid_at(obs, 2, 1)) && !is_solid_obs(grid_at(obs, 3, 1))
                    && is_solid_obs(grid_at(obs, 2, 2)) && is_solid_obs(grid_at(obs, 3, 2));
                int l_ok = !is_solid_obs(grid_at(obs, -2, 1)) && !is_solid_obs(grid_at(obs, -3, 1))
                    && is_solid_obs(grid_at(obs, -2, 2)) && is_solid_obs(grid_at(obs, -3, 2));
                if (r_ok) {
                    act[4] = wb_slot;
                    act[3] = 1; /* SE 2.0 tiles */
                    act[2] = (t % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
                    /* Jump briefly so SE 2.0-tile aim sweeps through floor_y - 1. */
                    if (t % 24 < 6)
                        act[1] = TR_PROG_VERT_JUMP;
                } else if (l_ok) {
                    act[4] = wb_slot;
                    act[3] = 3; /* SW 2.0 tiles */
                    act[2] = (t % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
                    if (t % 24 < 6)
                        act[1] = TR_PROG_VERT_JUMP;
                } else {
                    /* Walk to find a flat 2-tile spot; clear blocking tile if needed. */
                    int fdx = (walk_dir == TR_PROG_MOVE_RIGHT) ? 1 : -1;
                    act[0] = walk_dir;
                    if (is_solid_obs(grid_at(obs, fdx, 1)) || stuck_ticks > 15)
                        act[1] = TR_PROG_VERT_JUMP;
                    if (stuck_ticks > 100) {
                        walk_dir = (walk_dir == TR_PROG_MOVE_RIGHT)
                            ? TR_PROG_MOVE_LEFT : TR_PROG_MOVE_RIGHT;
                        stuck_ticks = 0;
                    }
                }
            }
        } else if (phase == 3) {
            /* Phase 3: equip Copper Pickaxe and mine down/sideways until M_STONE_20. */
            float cur_stone = cobs[31] * 50.0f;
            float cur_y = sim->players[0].position.y;
            if (cur_stone > last_stone + 0.5f || cur_y > max_y + 12.0f) {
                no_stone_ticks = 0;
                if (cur_stone > last_stone + 0.5f)
                    last_stone = cur_stone;
                if (cur_y > max_y)
                    max_y = cur_y;
            } else {
                no_stone_ticks++;
            }
            if (st.milestones & TR_PROG_M_STONE_20) {
                phase = 4;
            } else if (tunnel_ticks > 0 && pick_slot >= 0) {
                int cdy = (t / 15) % 3 - 1; /* -1, 0, +1 */
                act[0] = (tunnel_dir > 0) ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
                act[4] = pick_slot;
                act[3] = aim_for_delta(tunnel_dir * 2, cdy);
                act[2] = TR_PROG_USE_LEFT;
                if (stuck_ticks > 40)
                    act[1] = TR_PROG_VERT_JUMP;
                tunnel_ticks--;
                if (tunnel_ticks == 0) {
                    tunnel_dir = -tunnel_dir;
                    max_y = cur_y;
                }
            } else if (pick_slot >= 0) {
                if (no_stone_ticks > 400) {
                    tunnel_ticks = 300;
                    no_stone_ticks = 0;
                }
                /* Prefer any nearby ore or solid tile below/beside the player. */
                int best_dx = 0;
                int best_dy = 2;
                int found_target = 0;
                int dx;
                int dy;
                /* First check for ore within reach. */
                for (dy = -2; dy <= 2 && !found_target; dy++) {
                    for (dx = -2; dx <= 2 && !found_target; dx++) {
                        if (is_ore_obs(grid_at(obs, dx, dy))) {
                            best_dx = dx;
                            best_dy = dy;
                            found_target = 1;
                        }
                    }
                }
                /* Dig a 2-wide shaft straight down (clearing any blocking head/body tiles). */
                if (!found_target) {
                    static const int k_cands[9][2] = {
                        {0, 2}, {1, 2}, {-1, 2}, {1, 1}, {1, 0}, {1, -1}, {-1, 1}, {-1, 0}, {-1, -1}
                    };
                    int c;
                    for (c = 0; c < 9; c++) {
                        int cdx = k_cands[c][0];
                        int cdy = k_cands[c][1];
                        float tv = grid_at(obs, cdx, cdy);
                        if (is_solid_obs(tv) && !is_bench_obs(tv)) {
                            best_dx = cdx;
                            best_dy = cdy;
                            found_target = 1;
                            break;
                        }
                    }
                }
                act[4] = pick_slot;
                act[3] = aim_for_delta(best_dx, best_dy);
                act[2] = TR_PROG_USE_LEFT;
                /* Move continuously toward best_dx when it is off-center so we step over
                 * the supporting edge and fall down the 2-wide shaft. */
                if (best_dx > 0)
                    act[0] = TR_PROG_MOVE_RIGHT;
                else if (best_dx < 0)
                    act[0] = TR_PROG_MOVE_LEFT;
                /* If stuck at the same spot (e.g. unmineable tile below), tunnel sideways. */
                if (stuck_ticks > 120) {
                    int hdir = ((t / 600) % 2 == 0) ? 1 : -1;
                    int cdy = (t / 15) % 3 - 1; /* -1, 0, +1 */
                    act[0] = (hdir > 0) ? TR_PROG_MOVE_RIGHT : TR_PROG_MOVE_LEFT;
                    act[3] = aim_for_delta(hdir * 2, cdy);
                    act[2] = TR_PROG_USE_LEFT;
                }
            }
        }

        /* Universal self-defense: if a hostile NPC is within 4 tiles in actor_obs,
         * equip sword and swing toward it. */
        if (sword_slot >= 0) {
            int npc_base = TR_PROG_GRID_CELLS + TR_PROG_PLAYER_STATE;
            int k;
            for (k = 0; k < TR_PROG_NPCS; k++) {
                float hostile = obs[npc_base + k * TR_PROG_NPC_FEAT + 4];
                if (hostile > 0.0f) {
                    float ndx = obs[npc_base + k * TR_PROG_NPC_FEAT + 0];
                    float ndy = obs[npc_base + k * TR_PROG_NPC_FEAT + 1];
                    if (ndx * ndx + ndy * ndy < (64.0f / 800.0f) * (64.0f / 800.0f)) {
                        act[4] = sword_slot;
                        act[3] = aim_for_delta((int)(ndx * 50.0f), (int)(ndy * 50.0f));
                        act[2] = (t % 2 == 0) ? TR_PROG_USE_LEFT : TR_PROG_USE_NONE;
                        break;
                    }
                }
            }
        }

        if (t % 1500 == 0 || phase != 0) {
            static int last_p = -1;
            if (phase != last_p || t % 1500 == 0) {
                printf("  t=%d phase=%d pos=(%.0f,%.0f) stone=%.0f wood=%.0f\n",
                       (int)t, phase, (double)sim->players[0].position.x / 16.0,
                       (double)sim->players[0].position.y / 16.0,
                       (double)(cobs[31] * 50.0f), (double)(cobs[30] * 50.0f));
                last_p = phase;
            }
        }
        rc = tr_prog_step(sim, &st, act);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL tick %d phase=%d rc=%d err=%s\n", (int)t, phase, rc, sim->err);
            free(mem);
            free(sim);
            return 1;
        }
        total_rew += tr_prog_reward(sim, &st, 1);

        if (sim->players[0].dead || sim->players[0].stat_life <= 0) {
            fprintf(stderr, "FAIL player died at tick %d phase=%d milestones=0x%03x pos=(%.0f,%.0f)\n",
                    (int)t, phase, (unsigned)st.milestones,
                    (double)sim->players[0].position.x / 16.0,
                    (double)sim->players[0].position.y / 16.0);
            free(mem);
            free(sim);
            return 1;
        }
    }

    tr_prog_observe_actor(sim, obs);
    tr_prog_observe_critic(sim, &st, cobs);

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

    printf("SCEN %s ticks=%d milestones=0x%03x reward=%.2f obs_sum=%.4f critic_sum=%.4f "
           "[wood1=%d wood10=%d craft_wb=%d place_wb=%d stone20=%d ore=%d]\n",
           scen, (int)st.ticks, (unsigned)st.milestones, (double)total_rew,
           (double)out->obs_checksum, (double)out->critic_checksum,
           (st.milestones & TR_PROG_M_WOOD_1) ? 1 : 0,
           (st.milestones & TR_PROG_M_WOOD_10) ? 1 : 0,
           (st.milestones & TR_PROG_M_CRAFT_BENCH) ? 1 : 0,
           (st.milestones & TR_PROG_M_PLACE_BENCH) ? 1 : 0,
           (st.milestones & TR_PROG_M_STONE_20) ? 1 : 0,
           (st.milestones & TR_PROG_M_MINE_ORE) ? 1 : 0);

    free(mem);
    free(sim);

    {
        uint32_t req = TR_PROG_M_WOOD_1 | TR_PROG_M_WOOD_10
            | TR_PROG_M_CRAFT_BENCH | TR_PROG_M_PLACE_BENCH | TR_PROG_M_STONE_20;
        if ((out->milestones & req) != req) {
            fprintf(stderr, "FAIL %s missing required milestones: got 0x%03x want 0x%03x\n",
                    scen, (unsigned)out->milestones, (unsigned)req);
            return 1;
        }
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

    /* Anti-rut cap: wood > 30, stone > 40, ore > 24 should cap delta rewards. */
    sim->players[0].inventory[20].type = 9; /* Wood */
    sim->players[0].inventory[20].stack = 30;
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
        if ((st.milestones & req_new) != req_new || r < 70.0f) {
            fprintf(stderr, "FAIL new milestones got=0x%05x want=0x%05x r=%.2f\n",
                    (unsigned)st.milestones, (unsigned)req_new, (double)r);
            free(mem);
            free(sim);
            return 1;
        }
    }

    /* Exploration novelty bonus caps at 64 cells. */
    for (i = 0; i < 80; i++) {
        sim->players[0].position.x = (float)((100 + i * 8) * 16);
        (void)tr_prog_reward(sim, &st, 1);
    }
    if (st.explore_count != 64) {
        fprintf(stderr, "FAIL explore_count expected 64, got %d\n", (int)st.explore_count);
        free(mem);
        free(sim);
        return 1;
    }

    printf("PASS milestones_and_shaping milestones=0x%05x explore=%d\n",
           (unsigned)st.milestones, (int)st.explore_count);
    free(mem);
    free(sim);
    return 0;
}

int main(int argc, char **argv)
{
    const char *base_scen = LUMINITE_ROOT "/out/golden/golden/scen/base-v2/scenario";
    const char *s2_scen = LUMINITE_ROOT "/out/progression-check/s2/scenario";
    int max_ticks = 12000;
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

    if (run_teacher(base_scen, max_ticks, &r_base1) != 0)
        return 1;
    if (run_teacher(base_scen, max_ticks, &r_base2) != 0)
        return 1;
    if (r_base1.ticks != r_base2.ticks || r_base1.milestones != r_base2.milestones
        || r_base1.obs_checksum != r_base2.obs_checksum
        || r_base1.critic_checksum != r_base2.critic_checksum) {
        fprintf(stderr, "FAIL non-deterministic rerun on base-v2\n");
        return 1;
    }
    printf("PASS determinism base-v2 ticks=%d milestones=0x%03x\n",
           (int)r_base1.ticks, (unsigned)r_base1.milestones);

    if (run_teacher(s2_scen, max_ticks, &r_s2) != 0)
        return 1;
    if (test_milestones_and_shaping(base_scen) != 0)
        return 1;
    printf("PASS test_prog_actions base-v2 + seed2 + milestones\n");
    return 0;
}
