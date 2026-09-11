/* Exact port of NPC.AI_007_TownEntities for NPC type 37 (Old Man).
 * Oracle: NPC.cs 39955-42169. Unreached branches stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y) || !w->liquid) return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return tr_worldgen_tile_lava(w, tid(w, x, y));
}

static int32_t i32_abs(int32_t v)
{
    return v < 0 ? -v : v;
}

static int i32_sign(int32_t v)
{
    if (v > 0) return 1;
    if (v < 0) return -1;
    return 0;
}

/* WorldGen.SolidOrSlopedTile. WorldGen.cs 51879-51895. */
static int solid_or_sloped(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;
    if (!tile_in(w, x, y)) return 0;
    if (!tile_active(w, x, y)) return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (!tr_worldgen_tbl_solid(type) || tr_worldgen_tbl_solid_top(type))
        return 0;
    if (tile_actuated(w, x, y)) return 0;
    return 1;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_worldgen_in_world(x, y, 0, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

static int is_like_town(const tr_tick_npc_t *npc)
{
    if (tr_npc_sets_acts_like_town_npc(npc->type))
        return 1;
    return npc->town_npc ? 1 : 0;
}

/* Player.talkNPC is schema-skipped (compiler-generated backing field).
 * GetUninitializedObject restore leaves the int at 0. tick_accept may
 * override sim->player_talk_npc[i] from talk_npc. */
static int32_t player_talk_npc(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    return sim->player_talk_npc[i];
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int master_mode(const tr_tick_sim_t *sim)
{
    if (sim->world.override_for_master_mode)
        return 1;
    if (sim->world.get_good_world && expert_mode(sim))
        return 1;
    return 0;
}

static void update_home(tr_tick_npc_t *npc, int homeless, int32_t x, int32_t y)
{
    /* UpdateHomeTileState. NPC.cs 39928-39938. NetMessage skipped. */
    npc->homeless = homeless ? 1u : 0u;
    npc->home_tile_x = x;
    npc->home_tile_y = y;
}

/* AI_007_FindGoodRestingSpot. NPC.cs 39808-39879. Daytime returns home floor. */
static int find_resting_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             int32_t my_x, int32_t my_y,
                             int32_t *floor_x, int32_t *floor_y)
{
    int32_t fx;
    int32_t fy;
    (void)my_x;
    (void)my_y;
    fx = npc->home_tile_x;
    fy = npc->home_tile_y;
    if (fx == -1 || fy == -1) {
        *floor_x = fx;
        *floor_y = fy;
        return TR_TICK_OK;
    }
    while (!solid_or_sloped(&sim->ck->world, fx, fy)
           && fy < sim->world.max_tiles_y - 20)
        fy++;
    if (sim->world.day_time
        || (npc->ai[0] == 5.0f && i32_abs(my_x - fx) < 7 && i32_abs(my_y - fy) < 7)) {
        *floor_x = fx;
        *floor_y = fy;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_007 chair search NPC.cs 39833");
}

/* AI_007_TownEntities_IsInAGoodRestingSpot. NPC.cs 39790-39806. */
static int in_good_rest(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                        int32_t tile_x, int32_t tile_y,
                        int32_t ideal_x, int32_t ideal_y)
{
    if (!sim->world.day_time && npc->ai[0] == 5.0f) {
        if (i32_abs(tile_x - ideal_x) <= 7)
            return i32_abs(tile_y - ideal_y) <= 7;
        return 0;
    }
    if ((npc->type == 361 || npc->type == 445 || npc->type == 687) && npc->wet)
        return 0;
    if (tile_x == ideal_x)
        return tile_y == ideal_y;
    return 0;
}

/* AI_007_TownEntities_GetWalkPrediction. NPC.cs 42279-42341.
 * PlotTileLine is only reached when townNPC && ai[1] < 30. */
static int get_walk_prediction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               int32_t my_tile_x, int32_t home_floor_x,
                               int can_breath, int drowning,
                               int32_t tile_x, int32_t tile_y,
                               int *keepwalking, int *avoid_falling)
{
    int near_home;
    int j;
    int num = 0;
    int lava = 0;
    int32_t hit_x = 0;
    int32_t hit_y = 0;
    const tr_world_t *w = &sim->ck->world;

    *keepwalking = 0;
    *avoid_falling = 1;
    near_home = (my_tile_x >= home_floor_x - 35 && my_tile_x <= home_floor_x + 35);
    if (npc->town_npc && npc->ai[1] < 30.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PlotTileLine SearchAvoidedByNPCs NPC.cs 42285");
    }
    if (!*keepwalking && drowning)
        *keepwalking = 1;
    if (*avoid_falling
        && (tr_npc_sets_town_critter(npc->type)
            || (!near_home
                && npc->direction == i32_sign(home_floor_x - my_tile_x))))
        *avoid_falling = 0;
    if (!*avoid_falling)
        return TR_TICK_OK;

    for (j = -1; j <= 4; j++) {
        int32_t y = tile_y + j;
        if (tile_liquid(w, tile_x, y) > 0) {
            num++;
            if (tile_lava(w, tile_x, y)) {
                lava = 1;
                break;
            }
        }
        if (tile_nactive(w, tile_x, y)
            && tr_worldgen_tbl_solid((int32_t)tile_type_at(w, tile_x, y))) {
            if (num > 0) {
                hit_x = tile_x;
                hit_y = y;
            }
            *avoid_falling = 0;
            break;
        }
    }
    *avoid_falling = *avoid_falling || lava;
    if ((double)num >= ceil((float)npc->height / 16.0f))
        *avoid_falling = 1;
    if (!*avoid_falling && hit_x != 0 && hit_y != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetWalkPrediction DrownCollision NPC.cs 42339");
    }
    (void)can_breath;
    return TR_TICK_OK;
}

static int apply_defense(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float *out_num2)
{
    float num2 = 1.0f;
    /* NPC.cs 39977-39982. */
    if (master_mode(sim))
        npc->defense = npc->dryad_ward ? (npc->def_defense + 14) : npc->def_defense;
    else if (expert_mode(sim))
        npc->defense = npc->dryad_ward ? (npc->def_defense + 10) : npc->def_defense;
    else
        npc->defense = npc->dryad_ward ? (npc->def_defense + 6) : npc->def_defense;

    if (!is_like_town(npc)) {
        if (out_num2)
            *out_num2 = num2;
        return TR_TICK_OK;
    }

    if (sim->world.npc_combat_book_was_used) {
        num2 += 0.2f;
        npc->defense += 6;
    }
    if (sim->world.npc_combat_book_volume_two_was_used) {
        num2 += 0.2f;
        npc->defense += 6;
    }
    if (sim->world.npc_downed_boss1) {
        num2 += 0.1f;
        npc->defense += 3;
    }
    if (sim->world.npc_downed_boss2) {
        num2 += 0.1f;
        npc->defense += 3;
    }
    if (sim->world.npc_downed_boss3) {
        num2 += 0.1f;
        npc->defense += 3;
    }
    if (sim->world.npc_downed_queen_bee) {
        num2 += 0.1f;
        npc->defense += 3;
    }
    if (sim->world.hard_mode) {
        num2 += 0.4f;
        npc->defense += 12;
    }
    if (sim->world.npc_downed_queen_slime) {
        num2 += 0.15f;
        npc->defense += 6;
    }
    if (sim->world.npc_downed_mech_boss1) {
        num2 += 0.15f;
        npc->defense += 6;
    }
    if (sim->world.npc_downed_mech_boss2) {
        num2 += 0.15f;
        npc->defense += 6;
    }
    if (sim->world.npc_downed_mech_boss3) {
        num2 += 0.15f;
        npc->defense += 6;
    }
    if (sim->world.npc_downed_plant_boss) {
        num2 += 0.15f;
        npc->defense += 8;
    }
    if (sim->world.npc_downed_empress_of_light) {
        num2 += 0.15f;
        npc->defense += 8;
    }
    if (sim->world.npc_downed_golem_boss) {
        num2 += 0.15f;
        npc->defense += 8;
    }
    if (sim->world.npc_downed_ancient_cultist) {
        num2 += 0.15f;
        npc->defense += 8;
    }
    if (out_num2)
        *out_num2 = num2;
    return TR_TICK_OK;
}

int tr_npc_style7_supported_type(int32_t type)
{
    return type == 37;
}

int tr_npc_ai_style_007(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int flag3 = 0;
    int flag5;
    int flag6;
    int flag7;
    int flag8;
    int flag9;
    int flag13 = 0;
    int flag14 = 0;
    int rc;
    int32_t type;
    int32_t num = 300;
    int32_t num6;
    int32_t num7;
    int32_t num11 = 0;
    int32_t num12 = -1;
    int32_t num13 = -1;
    int32_t floor_x = 0;
    int32_t floor_y = 0;
    int32_t j;
    int32_t pn;
    float num2 = 1.0f;
    float num8;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 has no checkpoint");
    type = npc->type;
    if (type != 37 && type != 22 && !tr_npc_town_attack_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 type=%d NPC.cs 39955", (int)type);
    if (type == 638 || type == 656 || tr_npc_sets_is_town_slime(type))
        num = 0;

    flag = sim->world.raining ? 1 : 0;
    if (!sim->world.day_time)
        flag = 1;
    if (sim->world.eclipse)
        flag = 1;
    if (sim->world.slime_rain)
        flag = 1;

    /* NPC.cs 39957. IsShimmerVariant: townNpcVariationIndex==1 && set. */
    if (type >= 0 && type < 688)
        sim->world.npc_shimmered_town_npcs[type] =
            (npc->town_npc_variation_index == 1
             && tr_npc_sets_shimmer_town_transform(type)) ? 1u : 0u;

    rc = apply_defense(sim, npc, &num2);
    if (rc != TR_TICK_OK) return rc;

    if (type == 142 && sim->world.net_mode != 1 && !sim->world.x_mas)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Santa strike NPC.cs 40064");

    npc->dont_take_damage = 0;
    if (npc->ai[0] == 25.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 shimmer state NPC.cs 40122");

    if (type >= 0 && tr_npc_sets_town_critter(type) && npc->target == 255)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented town critter TargetClosest NPC.cs 40198");
    if (npc->home_tile_x == -1 && npc->home_tile_y == -1
        && npc->velocity.y == 0.0f && !npc->shimmering) {
        /* UpdateHomeTileState. NPC.cs 40213-40215 / 39928-39938.
         * GetHouseholdStatus is a pure read. NetMessage.SendData returns
         * immediately when netMode == 0. Overlap: npc-style7. */
        int32_t hx = tr_f32_to_i32(npc_center_x(npc)) / 16;
        int32_t hy = tr_f32_to_i32(npc->position.y + (float)npc->height + 4.0f)
            / 16;
        update_home(npc, npc->homeless ? 1 : 0, hx, hy);
    }

    num6 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num7 = tr_f32_to_i32(npc->position.y + (float)npc->height + 1.0f) / 16;
    rc = find_resting_spot(sim, npc, num6, num7, &floor_x, &floor_y);
    if (rc != TR_TICK_OK) return rc;

    npc->direction_y = -1;
    if (npc->direction == 0)
        npc->direction = 1;

    if (npc->ai[0] != 24.0f) {
        pn = sim->player_count;
        if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
        for (j = 0; j < pn && j < 255; j++) {
            tr_tick_player_t *pl = &sim->players[j];
            if (!pl->active) continue;
            if (player_talk_npc(sim, j) != npc->who_am_i) continue;
            flag3 = 1;
            if (npc->ai[0] != 0.0f)
                npc->net_update = 1;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 300.0f;
            npc->local_ai[3] = 100.0f;
            if (pl->position.x + (float)(pl->width / 2)
                < npc->position.x + (float)(npc->width / 2))
                npc->direction = -1;
            else
                npc->direction = 1;
        }
    }

    if (npc->ai[3] == 1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Old Man despawn ai[3] NPC.cs 40246");

    if (type == 37 && sim->world.net_mode != 1) {
        update_home(npc, 0, sim->world.dungeon_x, sim->world.dungeon_y);
        if (sim->world.npc_downed_boss3)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Old Man downedBoss3 NPC.cs 40259");
    }

    if (!in_world(sim, num6, num7))
        return TR_TICK_OK;
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client section load AI_007 NPC.cs 40296");

    {
        uint16_t tt = tile_type_at(&sim->ck->world, num6, num7);
        int dungeon = (tt < 699 && sim->world.tile_dungeon[tt]) ? 1 : 0;
        if (!npc->homeless && sim->world.net_mode != 1 && npc->town_npc
            && (flag || (type == 37 && dungeon))
            && !in_good_rest(sim, npc, num6, num7, floor_x, floor_y)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 teleport home NPC.cs 40299");
        }
    }

    flag5 = (type == 300 || type == 447 || type == 610);
    flag6 = (type == 616 || type == 617 || type == 625);
    flag7 = (type == 361 || type == 445 || type == 687);
    flag8 = tr_npc_sets_is_town_slime(type);
    flag9 = flag6 || flag7;
    num8 = 200.0f;
    if (tr_npc_sets_danger_detect_range(type) != -1)
        num8 = (float)tr_npc_sets_danger_detect_range(type);

    if (!flag6 && sim->world.net_mode != 1 && !flag3) {
        rc = tr_npc_ai_007_search_hostiles(sim, npc, num8, &flag13, &flag14,
                                           &num11, &num12, &num13);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->ai[0] == 0.0f) {
        int keepwalking = 0;
        int avoid = 0;
        int flag16 = 1;
        int32_t tile_x2;
        int32_t tile_y2;
        int drowning2;

        if (npc->local_ai[3] > 0.0f)
            npc->local_ai[3] -= 1.0f;

        if ((flag7 || flag8) && npc->wet)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 wet slime/frog walk NPC.cs 40444");

        if (flag && !flag3 && !tr_npc_sets_town_critter(type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 rain/night home walk NPC.cs 40451");

        if (flag5)
            npc->velocity.x *= 0.5f;
        if (npc->velocity.x > 0.1f)
            npc->velocity.x -= 0.1f;
        else if (npc->velocity.x < -0.1f)
            npc->velocity.x += 0.1f;
        else
            npc->velocity.x = 0.0f;

        if (sim->world.net_mode != 1) {
            if (!flag3 && tr_npc_sets_is_town_pet(type) && npc->ai[1] >= 100.0f
                && npc->ai[1] <= 150.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_007 pet idle anim NPC.cs 40497");
            if (npc->ai[1] > 0.0f)
                npc->ai[1] -= 1.0f;
            tile_x2 = tr_f32_to_i32(
                (npc->position.x + (float)(npc->width / 2)
                 + (float)(15 * npc->direction)) / 16.0f);
            tile_y2 = tr_f32_to_i32(
                (npc->position.y + (float)npc->height - 16.0f) / 16.0f);
            drowning2 = npc->wet && !flag9;
            rc = get_walk_prediction(sim, npc, num6, floor_x, flag9, drowning2,
                                     tile_x2, tile_y2, &keepwalking, &avoid);
            if (rc != TR_TICK_OK) return rc;
            if (npc->wet && !flag9)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_007 drown walk NPC.cs 40508");
            if (avoid)
                flag16 = 0;
            if (npc->ai[1] <= 0.0f) {
                if (flag16 && !avoid) {
                    npc->ai[0] = 1.0f;
                    npc->ai[1] = 200.0f
                        + (float)tr_rng_next_max(&sim->main_rand, 300, 40528u);
                    npc->ai[2] = 0.0f;
                    if (tr_npc_sets_town_critter(type))
                        npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand,
                                                               200, 400, 40531u);
                    npc->local_ai[3] = 0.0f;
                    npc->net_update = 1;
                } else {
                    npc->direction *= -1;
                    npc->ai[1] = 60.0f
                        + (float)tr_rng_next_max(&sim->main_rand, 120, 40538u);
                    npc->net_update = 1;
                }
            }
        }

        if (sim->world.net_mode != 1
            && (!flag || in_good_rest(sim, npc, num6, num7, floor_x, floor_y))) {
            if (num6 < floor_x - 25 || num6 > floor_x + 25) {
                if (npc->local_ai[3] == 0.0f) {
                    if (num6 < floor_x - 50 && npc->direction == -1) {
                        npc->direction = 1;
                        npc->net_update = 1;
                    } else if (num6 > floor_x + 50 && npc->direction == 1) {
                        npc->direction = -1;
                        npc->net_update = 1;
                    }
                }
            } else if (tr_rng_next_max(&sim->main_rand, 80, 40558u) == 0
                       && npc->local_ai[3] == 0.0f) {
                npc->local_ai[3] = 200.0f;
                npc->direction *= -1;
                npc->net_update = 1;
            }
        }
    } else if (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f) {
        /* Talking. NPC.cs 40945-40974. */
        npc->velocity.x *= 0.8f;
        npc->ai[1] -= 1.0f;
        if (npc->ai[1] <= 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_007 talk expire NPC.cs 40967");
    } else if (npc->ai[0] == 10.0f || npc->ai[0] == 12.0f || npc->ai[0] == 13.0f
               || npc->ai[0] == 14.0f || npc->ai[0] == 15.0f) {
        rc = tr_npc_ai_007_attack_state(sim, npc, num2, flag13, num11, num12,
                                        num13);
        if (rc != TR_TICK_OK) return rc;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 ai[0]=%g NPC.cs 40565",
                                (double)npc->ai[0]);
    }

    if (flag8 && npc->wet)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 town slime wet NPC.cs 41801");
    if ((flag6 || flag7) && npc->wet)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 frog/goldfish wet NPC.cs 41816");

    rc = tr_npc_ai_007_social_attack(sim, npc, flag3, flag13, flag14, num,
                                     num11, num12, num13);
    if (rc != TR_TICK_OK) return rc;

    if (type == 681 || type == 683 || type == 687)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 lighting NPC.cs 42153");
    return TR_TICK_OK;
}
