/* Exact port of NPC.AI_007_TownEntities for NPC type 37 (Old Man).
 * Oracle: NPC.cs 39955-42169. Unreached branches stay fail-closed. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/npc.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world/door.h"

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

static int16_t tile_frame_y_at(const tr_world_t *w, int32_t x, int32_t y);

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
    *floor_x = fx;
    *floor_y = fy;
    /* Chair search. NPC.cs 39824-39878. */
    {
        const tr_world_t *w = &sim->ck->world;
        int32_t best = -1;
        int32_t bx = -1, by = -1;
        int32_t i, j, k;
        if (npc->type == 638 || npc->type == 656 || tr_npc_sets_is_town_slime(npc->type)
            || npc->ai[0] == 5.0f)
            return TR_TICK_OK;
        for (i = fx - 7; i <= fx + 7; i++) {
            for (j = fy + 1; j >= fy - 6; j--) {
                int32_t d;
                if (!tile_in(w, i, j))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_007 chair search out of world NPC.cs 39838");
                if (!tile_active(w, i, j)
                    || !tr_tile_sets_can_be_sat_on_for_npcs((int32_t)tile_type_at(w, i, j)))
                    continue;
                d = i32_abs(i - fx) + i32_abs(j - fy);
                if (best == -1 || d < best) {
                    best = d;
                    bx = i;
                    by = j;
                }
            }
        }
        if (best == -1)
            return TR_TICK_OK;
        {
            uint16_t t2 = tile_type_at(w, bx, by);
            if (t2 == 497 || t2 == 15) {
                if (tile_frame_y_at(w, bx, by) % 40 != 0)
                    by--;
                by += 2;
            } else if (t2 >= 693) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_007 modded chair NPC.cs 39865");
            }
        }
        for (k = 0; k < 200 && k < sim->npc_count && k < TR_TICK_SIM_NPC_CAP; k++) {
            const tr_tick_npc_t *o = &sim->npcs[k];
            if (o->active && o->ai_style == 7 && o->town_npc && o->ai[0] == 5.0f
                && (tr_f32_to_i32(o->position.x + (float)(o->width / 2)) >> 4) == bx
                && (tr_f32_to_i32(o->position.y + (float)o->height + -2.0f) >> 4) == by)
                return TR_TICK_OK;
        }
        *floor_x = bx;
        *floor_y = by;
    }
    return TR_TICK_OK;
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
    int rc;
    int num = 0;
    int lava = 0;
    int32_t hit_x = 0;
    int32_t hit_y = 0;
    const tr_world_t *w = &sim->ck->world;

    *keepwalking = 0;
    *avoid_falling = 1;
    near_home = (my_tile_x >= home_floor_x - 35 && my_tile_x <= home_floor_x + 35);
    if (npc->town_npc && npc->ai[1] < 30.0f) {
        rc = tr_npc_walk_prediction_keepwalking(sim, npc, keepwalking);
        if (rc != TR_TICK_OK)
            return rc;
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

static int live_solid(const tr_tick_sim_t *sim, int32_t type)
{
    return type >= 0 && type < 699 && sim->world.tile_solid[type] != 0;
}

static int live_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    return type >= 0 && type < 699 && sim->world.tile_solid_top[type] != 0;
}

static uint32_t tile_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->state[tid(w, x, y)].bits;
}

static int tile_half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (tile_bits(w, x, y) & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int)((tile_bits(w, x, y) & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int16_t tile_frame_y_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->state[tid(w, x, y)].frame_y;
}

/* Main.tileSolid && !Main.tileSolidTop on an nactive tile. */
static int solid_block(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t t = (int32_t)tile_type_at(w, x, y);
    return tile_nactive(w, x, y) && live_solid(sim, t) && !live_solid_top(sim, t);
}

static void npc_cq(const tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.SolidTilesVersatile. Collision.cs 2459-2468. */
static int solid_tiles_versatile(tr_tick_sim_t *sim, const tr_collision_query_t *cq,
                                 int32_t sx, int32_t ex, int32_t sy, int32_t ey,
                                 int *out)
{
    int32_t t;
    if (sx > ex) { t = sx; sx = ex; ex = t; }
    if (sy > ey) { t = sy; sy = ey; ey = t; }
    if (tr_collision_solid_tiles(cq, sx, ex, sy, ey, out) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTiles Collision.cs 2467");
    return TR_TICK_OK;
}

/* Collision.StepDown, gravDir 1, waterWalk false. Collision.cs 2536-2586. */
static void npc_step_down(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t width = npc->width;
    int32_t height = npc->height;
    float vx = npc->position.x + npc->velocity.x;
    float vy = (float)floor((double)((npc->position.y + (float)height) / 16.0f)) * 16.0f
        - (float)height;
    int32_t num = tr_f32_to_i32(vx / 16.0f);
    int32_t num2 = tr_f32_to_i32((vx + (float)width) / 16.0f);
    int32_t num3 = tr_f32_to_i32((vy + (float)height + 4.0f) / 16.0f);
    int32_t num4 = height / 16 + ((height % 16 != 0) ? 1 : 0);
    float num5 = (float)((num3 + num4) * 16);
    float num6 = sim->world.bottom_world / 16.0f - 42.0f;
    float num10;
    int32_t i, j;

    for (i = num; i <= num2; i++) {
        for (j = num3; j <= num3 + 1; j++) {
            int32_t t;
            if (!tr_worldgen_in_world(i, j, 1, sim->world.max_tiles_x, sim->world.max_tiles_y))
                continue;
            t = (int32_t)tile_type_at(w, i, j);
            if ((float)j >= num6
                || (tile_nactive(w, i, j) && (live_solid(sim, t) || live_solid_top(sim, t)))) {
                int32_t num9 = j * 16;
                float fx = (float)(i * 16);
                float fy = (float)(j * 16 - 17);
                if (tile_half_at(w, i, j))
                    num9 += 8;
                /* Utils.FloatIntersect. */
                if (fx < npc->position.x + (float)width && npc->position.x < fx + 16.0f
                    && fy < npc->position.y + (float)height && npc->position.y < fy + 16.0f
                    && (float)num9 < num5)
                    num5 = (float)num9;
            }
        }
    }
    num10 = num5 - (npc->position.y + (float)height);
    if (num10 > 7.0f && num10 < 17.0f) {
        npc->step_speed = 1.5f;
        if (num10 > 9.0f)
            npc->step_speed = 2.5f;
        npc->gfx_off_y += npc->position.y + (float)height - num5;
        npc->position.y = num5 - (float)height;
    }
}

/* Collision.StepUp, gravDir 1. Collision.cs 2588-2705. */
static void npc_step_up(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int holds_matching,
                        int special_checks_mode)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t width = npc->width;
    int32_t height = npc->height;
    int32_t mx = sim->world.max_tiles_x;
    int32_t my = sim->world.max_tiles_y;
    int32_t num = 0;
    float vx, vy, cx;
    int32_t num2, num3, num4, i, j, t, t2;
    int flag = 1, flag2 = 1, flag3 = 1, flag4 = 1, flag5 = 1;
    int s;

    if (npc->velocity.x < 0.0f)
        num = -1;
    if (npc->velocity.x > 0.0f)
        num = 1;
    vx = npc->position.x + npc->velocity.x;
    vy = npc->position.y;
    num2 = tr_f32_to_i32((vx + (float)(width / 2) + (float)((width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f32_to_i32((vy + (float)height - 1.0f) / 16.0f);
    num4 = height / 16 + ((height % 16 != 0) ? 1 : 0);
    if (!tile_in(w, num2, num3))
        return;
    for (i = 1; i < num4 + 2; i++) {
        if (!tr_worldgen_in_world(num2, num3 - i, 0, mx, my))
            return;
    }
    if (!tr_worldgen_in_world(num2 - num, num3 - num4, 0, mx, my))
        return;
    for (j = 2; j < num4 + 1; j++) {
        t = (int32_t)tile_type_at(w, num2, num3 - j);
        flag = flag && (!tile_nactive(w, num2, num3 - j) || !live_solid(sim, t)
                        || live_solid_top(sim, t));
    }
    t = (int32_t)tile_type_at(w, num2 - num, num3 - num4);
    flag2 = flag2 && (!tile_nactive(w, num2 - num, num3 - num4) || !live_solid(sim, t)
                      || live_solid_top(sim, t));
    cx = npc->position.x + (float)(width / 2);
    if (!tile_in(w, num2, num3 - 1) || !tile_in(w, num2, num3 - (num4 + 1)))
        return;
    t = (int32_t)tile_type_at(w, num2, num3 - 1);
    t2 = (int32_t)tile_type_at(w, num2, num3 - (num4 + 1));
    s = tile_slope_at(w, num2, num3 - 1);
    flag3 = flag3 && (!tile_nactive(w, num2, num3 - 1) || !live_solid(sim, t)
                      || live_solid_top(sim, t)
                      || (s == 1 && cx > (float)(num2 * 16))
                      || (s == 2 && cx < (float)(num2 * 16 + 16))
                      || (tile_half_at(w, num2, num3 - 1)
                          && (!tile_nactive(w, num2, num3 - (num4 + 1))
                              || !live_solid(sim, t2) || live_solid_top(sim, t2))));
    t = (int32_t)tile_type_at(w, num2, num3);
    t2 = (int32_t)tile_type_at(w, num2, num3 - 1);
    if (special_checks_mode == 1)
        flag5 = !tr_tile_sets_ignored_by_npc_step_up(t);
    s = tile_slope_at(w, num2, num3);
    flag4 = flag4
        && ((tile_nactive(w, num2, num3)
             && (!(s == 1 || s == 2) || (s == 1 && cx < (float)(num2 * 16))
                 || (s == 2 && cx > (float)(num2 * 16 + 16)))
             && (!(s == 1 || s == 2) || npc->position.y + (float)height > (float)(num3 * 16))
             && ((live_solid(sim, t) && !live_solid_top(sim, t))
                 || (holds_matching
                     && ((live_solid_top(sim, t) && tile_frame_y_at(w, num2, num3) == 0)
                         || tr_tile_sets_platforms(t))
                     && (!live_solid(sim, t2) || !tile_nactive(w, num2, num3 - 1))
                     && flag5)))
            || (tile_half_at(w, num2, num3 - 1) && tile_nactive(w, num2, num3 - 1)));
    flag4 = flag4 && (!live_solid_top(sim, t) || !live_solid_top(sim, t2));
    if (!((float)(num2 * 16) < vx + (float)width) || !((float)(num2 * 16 + 16) > vx))
        return;
    if (!(flag4 && flag3 && flag && flag2))
        return;
    {
        float num5 = (float)(num3 * 16);
        float num6;
        if (tile_half_at(w, num2, num3 - 1))
            num5 -= 8.0f;
        else if (tile_half_at(w, num2, num3))
            num5 += 8.0f;
        if (!(num5 < vy + (float)height))
            return;
        num6 = vy + (float)height - num5;
        if ((double)num6 <= 16.1) {
            npc->gfx_off_y += npc->position.y + (float)height - num5;
            npc->position.y = num5 - (float)height;
            npc->step_speed = (num6 < 9.0f) ? 1.0f : 2.0f;
        }
    }
}

/* AI_007_TryForcingSitting. NPC.cs 39881-39926. */
static int try_forcing_sitting(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               int32_t floor_x, int32_t floor_y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t ty = floor_y - 1;
    int flag = !tr_npc_sets_cannot_sit_on_furniture(npc->type)
        && !tr_npc_sets_is_town_slime(npc->type) && npc->ai[0] != 5.0f;
    if (flag)
        flag = tile_in(w, floor_x, ty) && tile_active(w, floor_x, ty)
            && tr_tile_sets_can_be_sat_on_for_npcs((int32_t)tile_type_at(w, floor_x, ty));
    if (flag)
        flag = tile_type_at(w, floor_x, ty) != 15 || tile_frame_y_at(w, floor_x, ty) < 1080
            || tile_frame_y_at(w, floor_x, ty) > 1098;
    if (flag)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007_TryForcingSitting SitDown NPC.cs 39902");
    return TR_TICK_OK;
}

/* NPC.cs 40298-40319: teleport home when no player is near the NPC or
 * its home floor; AI_007_TownEntities_TeleportToHome NPC.cs 42243-42277. */
static int maybe_teleport_home(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               int32_t floor_x, int32_t floor_y)
{
    const int32_t sw = 1920, sh = 1080, srx = 62, sry = 35; /* NPC.cs 159-164 */
    int flag4 = 1;
    int32_t k, l, pn, i;

    pn = sim->player_count;
    if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
    for (k = 0; k < 2 && flag4; k++) {
        int32_t rx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)
                                   - (float)(sw / 2) - (float)srx);
        int32_t ry = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)
                                   - (float)(sh / 2) - (float)sry);
        int32_t rw = sw + srx * 2;
        int32_t rh = sh + sry * 2;
        if (k == 1) {
            rx = floor_x * 16 + 8 - sw / 2 - srx;
            ry = floor_y * 16 + 8 - sh / 2 - sry;
        }
        for (l = 0; l < pn && l < 255; l++) {
            const tr_tick_player_t *pl = &sim->players[l];
            int32_t px, py;
            if (!pl->active) continue;
            px = tr_f32_to_i32(pl->position.x);
            py = tr_f32_to_i32(pl->position.y);
            if (px < rx + rw && rx < px + pl->width && py < ry + rh && ry < py + pl->height) {
                flag4 = 0;
                break;
            }
        }
    }
    if (!flag4)
        return TR_TICK_OK;
    for (i = 0; i < 3; i++) {
        int32_t num = (i == 0) ? 0 : (i == 1) ? -1 : 1;
        int32_t num2 = floor_x + num;
        if (npc->type != 37)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented TeleportToHome SolidTiles NPC.cs 42261");
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->position.x = (float)(num2 * 16 + 8 - npc->width / 2);
        npc->position.y = (float)(floor_y * 16 - npc->height) - 0.1f;
        npc->net_update = 1;
        return try_forcing_sitting(sim, npc, floor_x, floor_y);
    }
    return TR_TICK_OK;
}

/* AI_007 walk state ai[0] == 1. NPC.cs 40565-40924. flag11 and flag12
 * are IsTownSlime (flag8). */
static int walk_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int flag,
                      int flag5, int flag6, int flag7, int flag8, int flag9,
                      int flag13, int32_t num6, int32_t num7,
                      int32_t floor_x, int32_t floor_y)
{
    const tr_world_t *w = &sim->ck->world;
    tr_collision_query_t cq;
    int32_t type = npc->type;
    int flag17 = 0;
    float num17 = 1.0f;
    float num18 = 0.07f;
    int flag18;
    int rc;

    npc_cq(sim, &cq);
    if (sim->world.net_mode != 1 && flag
        && in_good_rest(sim, npc, num6, num7, floor_x, floor_y)
        && !tr_npc_sets_town_critter(type)) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 200.0f + (float)tr_rng_next_max(&sim->main_rand, 200, 40568u);
        npc->local_ai[3] = 60.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (!flag9
        && tr_collision_drown_collision(&cq, npc->position.x, npc->position.y,
                                        npc->width, npc->height, 1.0f, 1, &flag17) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 DrownCollision NPC.cs 40573");
    if (!flag17) {
        uint16_t tt = tile_type_at(w, num6, num7);
        if (sim->world.net_mode != 1 && !npc->homeless
            && !(tt < 699 && sim->world.tile_dungeon[tt])
            && (num6 < floor_x - 35 || num6 > floor_x + 35)) {
            if (npc->position.x < (float)(floor_x * 16) && npc->direction == -1)
                npc->ai[1] -= 5.0f;
            else if (npc->position.x > (float)(floor_x * 16) && npc->direction == 1)
                npc->ai[1] -= 5.0f;
        }
        npc->ai[1] -= 1.0f;
    }
    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 300.0f + (float)tr_rng_next_max(&sim->main_rand, 300, 40587u);
        npc->ai[2] = 0.0f;
        if (tr_npc_sets_town_critter(type))
            npc->ai[1] -= (float)tr_rng_next_max(&sim->main_rand, 100, 40590u);
        else
            npc->ai[1] += (float)tr_rng_next_max(&sim->main_rand, 900, 40592u);
        npc->local_ai[3] = 60.0f;
        npc->net_update = 1;
    }
    if (npc->close_door) {
        float dcx = (npc->position.x + (float)(npc->width / 2)) / 16.0f;
        if (dcx > (float)(npc->door_x + 2) || dcx < (float)(npc->door_x - 2)) {
            /* Framing.GetTileSafely; TileLoader.CloseDoorID is >= 0 only
             * for type 11 (OpenDoor). NPC.cs 40598-40626. */
            uint16_t dt = tile_type_at(w, npc->door_x, npc->door_y);
            float dcy = (npc->position.y + (float)(npc->height / 2)) / 16.0f;
            if (dt == 11) {
                int closed = 0;
                rc = tr_world_close_door(sim, npc->door_x, npc->door_y, 0, &closed);
                if (rc != TR_TICK_OK) return rc;
                if (closed)
                    npc->close_door = 0;
                if (dcx > (float)(npc->door_x + 4) || dcx < (float)(npc->door_x - 4)
                    || dcy > (float)(npc->door_y + 4) || dcy < (float)(npc->door_y - 4))
                    npc->close_door = 0;
            } else if (dt == 389) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_007 ShiftTallGate close NPC.cs 40613");
            } else {
                npc->close_door = 0;
            }
        }
    }
    if (type == 614 && flag13) {
        num17 = 1.5f;
        num18 = 0.1f;
    } else if (type == 299 || type == 539 || type == 538 || (type >= 639 && type <= 645)) {
        num17 = 1.5f;
    } else if (flag6) {
        if (npc->wet) {
            num18 = 1.0f;
            num17 = 2.0f;
        } else {
            num18 = 0.07f;
            num17 = 0.5f;
        }
    }
    if (type == 625) {
        if (npc->wet) {
            num18 = 1.0f;
            num17 = 2.5f;
        } else {
            num18 = 0.07f;
            num17 = 0.2f;
        }
    }
    if (flag5) {
        num17 = 2.0f;
        num18 = 1.0f;
    }
    if (npc->friendly && (flag13 || flag17)) {
        float num19;
        num17 = 1.5f;
        num19 = 1.0f - (float)npc->life / (float)npc->life_max;
        num17 += num19 * 0.9f;
        num18 = 0.1f;
    }
    if (flag8 && npc->wet) {
        num17 = 2.0f;
        num18 = 0.2f;
    }
    if (flag7 && npc->wet) {
        if (fabsf(npc->velocity.x) < 0.05f && fabsf(npc->velocity.y) < 0.05f)
            npc->velocity.x += num17 * 10.0f * (float)npc->direction;
        else
            npc->velocity.x *= 0.9f;
    } else if (npc->velocity.x < 0.0f - num17 || npc->velocity.x > num17) {
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            npc->velocity.y *= 0.8f;
        }
    } else if (npc->velocity.x < num17 && npc->direction == 1) {
        npc->velocity.x += num18;
        if (npc->velocity.x > num17)
            npc->velocity.x = num17;
    } else if (npc->velocity.x > 0.0f - num17 && npc->direction == -1) {
        npc->velocity.x -= num18;
        if (npc->velocity.x > num17)
            npc->velocity.x = num17;
    }
    flag18 = 1;
    if ((float)(npc->home_tile_y * 16 - 32) > npc->position.y)
        flag18 = 0;
    if (!flag18 && npc->velocity.y == 0.0f)
        npc_step_down(sim, npc);
    if (npc->velocity.y >= 0.0f)
        npc_step_up(sim, npc, flag18, 1);

    if (npc->velocity.y == 0.0f) {
        int32_t num20 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                                       + (float)(15 * npc->direction)) / 16.0f);
        int32_t num21 = tr_f32_to_i32((npc->position.y + (float)npc->height - 16.0f) / 16.0f);
        const float num22 = 180.0f;
        int keepwalking3 = 0;
        int avoid3 = 0;
        int flag19 = 0;
        int flag20 = 0;
        int flag21;
        int32_t t5;

        rc = get_walk_prediction(sim, npc, num6, floor_x, flag9, flag17, num20, num21,
                                 &keepwalking3, &avoid3);
        if (rc != TR_TICK_OK) return rc;
        /* AI_007_TownEntities_CheckIfWillDrown returns its argument. */
        if (npc->wet && !flag9 && npc->town_npc && (flag20 = flag17) != 0
            && npc->local_ai[3] <= 0.0f) {
            int32_t num23 = 0;
            int32_t n;
            float num24 = 0.3f;
            float num25;
            avoid3 = 1;
            npc->local_ai[3] = num22;
            for (n = 0; n <= 10 && tile_liquid(w, num20 - npc->direction, num21 - n) != 0; n++)
                num23++;
            num25 = (float)sqrt((double)((float)(num23 * 16 + 16) * 2.0f * num24));
            if (num25 > 26.0f)
                num25 = 26.0f;
            npc->velocity.y = 0.0f - num25;
            npc->local_ai[3] = npc->position.x;
            flag19 = 1;
        }
        if (avoid3 && !flag19) {
            int32_t num26 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
            int32_t num27 = 0;
            int32_t k;
            for (k = -1; k <= 1; k++) {
                if (tile_nactive(w, num26 + k, num21 + 1)
                    && live_solid(sim, (int32_t)tile_type_at(w, num26 + k, num21 + 1)))
                    num27++;
            }
            if (num27 <= 2) {
                if (npc->velocity.x != 0.0f)
                    npc->net_update = 1;
                keepwalking3 = 0;
                avoid3 = 0;
                npc->ai[0] = 0.0f;
                npc->ai[1] = 50.0f + (float)tr_rng_next_max(&sim->main_rand, 50, 40746u);
                npc->ai[2] = 0.0f;
                npc->local_ai[3] = 40.0f;
            }
        }
        if (npc->position.x == npc->local_ai[3] && !flag19) {
            npc->direction *= -1;
            npc->net_update = 1;
            npc->local_ai[3] = num22;
        }
        if (flag17 && !flag19) {
            if (npc->local_ai[3] > num22)
                npc->local_ai[3] = num22;
            if (npc->local_ai[3] > 0.0f)
                npc->local_ai[3] -= 1.0f;
        } else {
            npc->local_ai[3] = -1.0f;
        }
        flag21 = npc->height / 16 < 3;
        t5 = (int32_t)tile_type_at(w, num20, num21 - 2);
        if ((npc->town_npc || tr_npc_sets_allow_door_interaction(type))
            && tile_nactive(w, num20, num21 - 2) && (t5 == 10 || t5 == 388)
            && (tr_rng_next_max(&sim->main_rand, 10, 40777u) == 0 || flag)) {
            if (sim->world.net_mode != 1) {
                int opened = 0;
                rc = tr_world_open_door(sim, num20, num21 - 2, npc->direction, &opened);
                if (rc != TR_TICK_OK) return rc;
                if (!opened) {
                    rc = tr_world_open_door(sim, num20, num21 - 2, -npc->direction, &opened);
                    if (rc != TR_TICK_OK) return rc;
                }
                if (opened) {
                    npc->close_door = 1;
                    npc->door_x = num20;
                    npc->door_y = num21 - 2;
                    npc->net_update = 1;
                    npc->ai[1] += 80.0f;
                } else if (t5 == 388) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_007 ShiftTallGate open NPC.cs 40797");
                } else {
                    /* ShiftTallGate returns false for a non-388 tile. */
                    npc->direction *= -1;
                    npc->net_update = 1;
                }
            }
        } else {
            if ((npc->velocity.x < 0.0f && npc->direction == -1)
                || (npc->velocity.x > 0.0f && npc->direction == 1)) {
                int flag22 = 0;
                int flag23 = 0;
                int dir = npc->direction;
                int sv = 0;
                int st = 0;
                if (solid_block(sim, num20, num21 - 2)
                    && (!flag21 || solid_block(sim, num20, num21 - 1))) {
                    rc = solid_tiles_versatile(sim, &cq, num20 - dir * 2, num20 - dir,
                                               num21 - 5, num21 - 1, &sv);
                    if (rc != TR_TICK_OK) return rc;
                    if (!sv) {
                        rc = solid_tiles_versatile(sim, &cq, num20, num20, num21 - 5,
                                                   num21 - 3, &st);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (!sv && !st) {
                        npc->velocity.y = -6.0f;
                        npc->net_update = 1;
                    } else if (flag5) {
                        /* NPC.cs 40828-40833. WorldGen.SolidTile. */
                        int32_t sx = tr_f32_to_i32(npc_center_x(npc) / 16.0f) + npc->direction;
                        int32_t sy = tr_f32_to_i32((npc->position.y + (float)(npc->height / 2)) / 16.0f);
                        uint32_t b = tile_bits(w, sx, sy);
                        int32_t stt = (int32_t)tile_type_at(w, sx, sy);
                        if ((b & TR_STATE_ACTIVE) && live_solid(sim, stt) && !live_solid_top(sim, stt)
                            && !(b & TR_STATE_HALF_BLOCK) && !(b & TR_STATE_SLOPE_MASK)
                            && !(b & TR_STATE_ACTUATED)) {
                            npc->direction *= -1;
                            npc->velocity.x *= 0.0f;
                            npc->net_update = 1;
                        }
                    } else if (flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else if (!flag20) {
                        flag22 = 1;
                    }
                } else if (solid_block(sim, num20, num21 - 1)) {
                    rc = solid_tiles_versatile(sim, &cq, num20 - dir * 2, num20 - dir,
                                               num21 - 4, num21 - 1, &sv);
                    if (rc != TR_TICK_OK) return rc;
                    if (!sv) {
                        rc = solid_tiles_versatile(sim, &cq, num20, num20, num21 - 4,
                                                   num21 - 2, &st);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (!sv && !st) {
                        npc->velocity.y = -5.0f;
                        npc->net_update = 1;
                    } else if (flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else {
                        flag22 = 1;
                    }
                } else if (npc->position.y + (float)npc->height - (float)(num21 * 16) > 20.0f
                           && tile_nactive(w, num20, num21)
                           && live_solid(sim, (int32_t)tile_type_at(w, num20, num21))
                           && !(tile_slope_at(w, num20, num21) == 1
                                || tile_slope_at(w, num20, num21) == 2)) {
                    rc = solid_tiles_versatile(sim, &cq, num20 - dir * 2, num20,
                                               num21 - 3, num21 - 1, &sv);
                    if (rc != TR_TICK_OK) return rc;
                    if (!sv) {
                        npc->velocity.y = -4.4f;
                        npc->net_update = 1;
                    } else if (flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else {
                        flag22 = 1;
                    }
                } else if (avoid3) {
                    if (!flag20)
                        flag22 = 1;
                    if (flag13)
                        flag23 = 1;
                } else if (flag8) {
                    rc = solid_tiles_versatile(sim, &cq, num20 - dir * 2, num20 - dir,
                                               num21 - 2, num21 - 1, &sv);
                    if (rc != TR_TICK_OK) return rc;
                    if (!sv) {
                        npc->velocity.y = -5.0f;
                        npc->net_update = 1;
                    }
                }
                if (flag23) {
                    keepwalking3 = 0;
                    npc->velocity.x = 0.0f;
                    npc->ai[0] = 8.0f;
                    npc->ai[1] = 240.0f;
                    npc->net_update = 1;
                }
                if (flag22) {
                    npc->direction *= -1;
                    npc->velocity.x *= -1.0f;
                    npc->net_update = 1;
                }
                if (keepwalking3) {
                    npc->ai[1] = 90.0f;
                    npc->net_update = 1;
                }
                if (npc->velocity.y < 0.0f)
                    npc->local_ai[3] = npc->position.x;
            }
            if (npc->velocity.y < 0.0f && npc->wet)
                npc->velocity.y *= 1.2f;
            if (npc->velocity.y < 0.0f && tr_npc_sets_town_critter(type) && !flag5)
                npc->velocity.y *= 1.2f;
        }
    } else if (flag8 && !npc->wet) {
        int32_t num29 = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
        int32_t num30 = tr_f32_to_i32((npc->position.y + (float)npc->height - 16.0f) / 16.0f);
        int32_t num31 = 0;
        int32_t a, b;
        for (a = -1; a <= 1; a++) {
            for (b = 1; b <= 6; b++) {
                if (tile_liquid(w, num29 + a, num30 + b) > 0
                    || (tile_nactive(w, num29 + a, num30 + b)
                        && live_solid(sim, (int32_t)tile_type_at(w, num29 + a, num30 + b))))
                    num31++;
            }
        }
        if (num31 <= 2) {
            if (npc->velocity.x != 0.0f)
                npc->net_update = 1;
            npc->velocity.x *= 0.2f;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 50.0f + (float)tr_rng_next_max(&sim->main_rand, 50, 40919u);
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 40.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_style7_supported_type(int32_t type)
{
    /* Old Man and the town critters (NPCID.Sets.TownCritter). */
    return type == 37 || (type >= 0 && tr_npc_sets_town_critter(type));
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
    if (type != 37 && type != 22 && !tr_npc_town_attack_supported_type(type)
        && !(type >= 0 && tr_npc_sets_town_critter(type)))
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

    if (type >= 0 && tr_npc_sets_town_critter(type) && npc->target == 255) {
        /* NPC.cs 40198-40212. */
        const tr_tick_player_t *tp;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "town critter target %d NPC.cs 40200", (int)npc->target);
        tp = &sim->players[npc->target];
        if (npc->position.x < tp->position.x) {
            npc->direction = 1;
            npc->sprite_direction = npc->direction;
        }
        if (npc->position.x > tp->position.x) {
            npc->direction = -1;
            npc->sprite_direction = npc->direction;
        }
        if (npc->home_tile_x == -1)
            update_home(npc, npc->homeless ? 1 : 0,
                        tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                        npc->home_tile_y);
    } else if (npc->home_tile_x == -1 && npc->home_tile_y == -1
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
            rc = maybe_teleport_home(sim, npc, floor_x, floor_y);
            if (rc != TR_TICK_OK) return rc;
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

        if (flag && !flag3 && !tr_npc_sets_town_critter(type)) {
            /* Rain or night: walk home, then sit. NPC.cs 40451-40480. */
            if (sim->world.net_mode != 1) {
                if (num6 == floor_x && num7 == floor_y) {
                    if (npc->velocity.x != 0.0f)
                        npc->net_update = 1;
                    if (npc->velocity.x > 0.1f) {
                        npc->velocity.x -= 0.1f;
                    } else if (npc->velocity.x < -0.1f) {
                        npc->velocity.x += 0.1f;
                    } else {
                        npc->velocity.x = 0.0f;
                        rc = try_forcing_sitting(sim, npc, floor_x, floor_y);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (tr_npc_sets_is_town_pet(type))
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented AI_007 pet idle anim NPC.cs 40469");
                } else {
                    npc->direction = (num6 > floor_x) ? -1 : 1;
                    npc->ai[0] = 1.0f;
                    npc->ai[1] = 200.0f
                        + (float)tr_rng_next_max(&sim->main_rand, 200, 40478u);
                    npc->ai[2] = 0.0f;
                    npc->local_ai[3] = 0.0f;
                    npc->net_update = 1;
                }
            }
            goto ai0_trailing;
        }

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

    ai0_trailing:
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
    } else if (npc->ai[0] == 1.0f) {
        rc = walk_state(sim, npc, flag, flag5, flag6, flag7, flag8, flag9, flag13,
                        num6, num7, floor_x, floor_y);
        if (rc != TR_TICK_OK) return rc;
    } else if (npc->ai[0] == 2.0f || npc->ai[0] == 11.0f) {
        /* NPC.cs 40925-40944. */
        if (sim->world.net_mode != 1) {
            npc->local_ai[3] -= 1.0f;
            if (tr_rng_next_max(&sim->main_rand, 60, 40929u) == 0
                && npc->local_ai[3] == 0.0f) {
                npc->local_ai[3] = 60.0f;
                npc->direction *= -1;
                npc->net_update = 1;
            }
        }
        npc->ai[1] -= 1.0f;
        npc->velocity.x *= 0.8f;
        if (npc->ai[1] <= 0.0f) {
            npc->local_ai[3] = 40.0f;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 60.0f + (float)tr_rng_next_max(&sim->main_rand, 60, 40941u);
            npc->net_update = 1;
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
