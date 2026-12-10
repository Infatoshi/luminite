/* Exact port of NPC.AI_007_TownEntities: town NPCs and town critters.
 * Oracle: NPC.cs 39790-42373. Combat states, the hostile search and the
 * social chain live in town_attack.c. Unreached branches stay fail-closed. */

#include "terraria/player/player.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world/door.h"
#include "terraria/npc/combat.h"
#include "terraria/tile_collision.h"
#include "terraria/collision_tile.h"
#include "terraria/light.h"
#include "terraria/world/update_world.h"

#include <math.h>
#include <string.h>

static void magic_aura_rgb(const tr_tick_npc_t *npc, float *r, float *g, float *b)
{
    /* NPC.GetMagicAuraColor().ToVector3(). NPC.cs GetMagicAuraColor. */
    int32_t t = npc->type;
    int32_t cr = tr_npc_sets_magic_aura_color_r(t), cg = tr_npc_sets_magic_aura_color_g(t),
            cb = tr_npc_sets_magic_aura_color_b(t);
    if (t == 160 && npc->town_npc_variation_index == 1) {
        int32_t s = cr;
        cr = cb;
        cb = s;
    }
    if (t == 20 && npc->town_npc_variation_index == 1) {
        cr = 90;
        cg = 20;
        cb = 210;
    }
    if (t == 663 && npc->town_npc_variation_index == 1) {
        cr = 255;
        cg = 0;
        cb = 77;
    }
    *r = (float)cr / 255.0f;
    *g = (float)cg / 255.0f;
    *b = (float)cb / 255.0f;
}

static int fail_line(tr_tick_sim_t *sim, const char *what, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_007 %s NPC.cs %d", what, (int)line);
}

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

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->state[tid(w, x, y)].frame_y;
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

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    return s == 1 || s == 2;
}

/* Main.tileSolid / Main.tileSolidTop. Types past 698 never reach here. */
static int msolid(const tr_tick_sim_t *sim, uint16_t type)
{
    return type < 699 && sim->world.tile_solid[type] != 0;
}

static int msolid_top(const tr_tick_sim_t *sim, uint16_t type)
{
    return type < 699 && sim->world.tile_solid_top[type] != 0;
}

/* tile.nactive() && Main.tileSolid[type]. */
static int nactive_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    return tile_nactive(w, x, y) && msolid(sim, tile_type_at(w, x, y));
}

/* tile.nactive() && Main.tileSolid[type] && !Main.tileSolidTop[type]. */
static int nactive_full_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t = tile_type_at(w, x, y);
    return tile_nactive(w, x, y) && msolid(sim, t) && !msolid_top(sim, t);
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

static int32_t to_tile_coord(float x)
{
    /* Vector2.ToTileCoordinates. Utils.cs 1035. */
    return tr_f32_to_i32(x) >> 4;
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

/* WorldGen.SolidTile(x, y). WorldGen.cs 51917. OOB is false. */
static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t;
    if (!tile_in(w, x, y) || !tile_active(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (!msolid(sim, t) || msolid_top(sim, t))
        return 0;
    if (tile_half(w, x, y) || tile_slope(w, x, y) != 0)
        return 0;
    if (tile_actuated(w, x, y))
        return 0;
    return 1;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float vec_dist(float ax, float ay, float bx, float by)
{
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t fluff)
{
    return tr_worldgen_in_world(x, y, fluff, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Collision.DrownCollision. Collision.cs 316. */
static int drown_collision(tr_tick_sim_t *sim, float x, float y, int32_t w,
                           int32_t h, int include_slopes, int *out)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    if (tr_collision_drown_collision(&cq, x, y, w, h, 1.0f, include_slopes, out)
        != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "AI_007 DrownCollision threw Collision.cs 316");
    return TR_TICK_OK;
}

/* Collision.SolidTiles(int, int, int, int). Collision.cs 2472. */
static int solid_tiles(tr_tick_sim_t *sim, int32_t x0, int32_t x1, int32_t y0,
                       int32_t y1, int *out)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    if (tr_collision_solid_tiles(&cq, x0, x1, y0, y1, out) != TR_CQ_OK)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "AI_007 SolidTiles threw Collision.cs 2472");
    return TR_TICK_OK;
}

/* Collision.SolidTilesVersatile. Collision.cs 2459-2468. */
static int solid_tiles_versatile(tr_tick_sim_t *sim, int32_t x0, int32_t x1,
                                 int32_t y0, int32_t y1, int *out)
{
    int32_t t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    return solid_tiles(sim, x0, x1, y0, y1, out);
}

static int can_hit_line(tr_tick_sim_t *sim, float x1, float y1, float x2, float y2)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, x1, y1, 0, 0, x2, y2, 0, 0);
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

static int player_can_talk(const tr_tick_player_t *pl)
{
    /* Player.CanBeTalkedTo. Player.cs 2713-2718. ShouldNotDraw is unbound 0. */
    if (!pl->active || pl->dead)
        return 0;
    return pl->stealth == 1.0f;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode. Main.cs 2644-2656. */
    return tr_npc_master_mode(sim);
}

static int32_t npc_limit(const tr_tick_sim_t *sim)
{
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    return n;
}

static int32_t player_limit(const tr_tick_sim_t *sim)
{
    int32_t n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255) n = 255;
    return n;
}

static void update_home(tr_tick_npc_t *npc, int homeless, int32_t x, int32_t y)
{
    /* UpdateHomeTileState. NPC.cs 39928-39938. GetHouseholdStatus is a pure
     * read and NetMessage.SendData has no clients to reach. */
    npc->homeless = homeless ? 1u : 0u;
    npc->home_tile_x = x;
    npc->home_tile_y = y;
}

/* (Bottom + UnitY * -2).ToTileCoordinates(). */
static void sit_point(const tr_tick_npc_t *npc, int32_t *x, int32_t *y)
{
    *x = to_tile_coord(npc_center_x(npc));
    *y = to_tile_coord(npc->position.y + (float)npc->height - 2.0f);
}

/* Any other aiStyle 7 town NPC sitting (ai[0] == 5) on tile (x, y). */
static int seat_taken(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int32_t n = npc_limit(sim);
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *o = &sim->npcs[i];
        int32_t ox;
        int32_t oy;
        if (!o->active || o->ai_style != 7 || !o->town_npc || o->ai[0] != 5.0f)
            continue;
        sit_point(o, &ox, &oy);
        if (ox == x && oy == y)
            return 1;
    }
    return 0;
}

/* NPC.SitDown on a vanilla chair. NPC.TML.cs 107-124 with
 * TileLoader.ModifySittingTargetInfo adding the vanilla Y offset back. */
static void sit_down(tr_tick_npc_t *npc, const tr_world_t *w, int32_t ax, int32_t ay)
{
    int32_t dir = (tile_frame_x(w, ax, ay) != 0) ? 1 : -1;
    float bx = (float)(ax * 16 + 8) + (float)(dir * 2);
    float by = (float)(ay * 16 + 16);
    npc->direction = dir;
    npc->position.x = bx - (float)(npc->width / 2);
    npc->position.y = by - (float)npc->height;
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

/* AI_007_FindGoodRestingSpot. NPC.cs 39808-39879. */
static int find_resting_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                             int32_t my_x, int32_t my_y,
                             int32_t *floor_x, int32_t *floor_y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t fx = npc->home_tile_x;
    int32_t fy = npc->home_tile_y;
    int32_t best = -1;
    int32_t bx = -1;
    int32_t by = -1;
    int32_t i;
    int32_t j;
    int32_t type = npc->type;

    *floor_x = fx;
    *floor_y = fy;
    if (fx == -1 || fy == -1)
        return TR_TICK_OK;
    while (!solid_or_sloped(w, fx, fy) && fy < sim->world.max_tiles_y - 20)
        fy++;
    *floor_y = fy;
    if (sim->world.day_time
        || (npc->ai[0] == 5.0f && i32_abs(my_x - fx) < 7 && i32_abs(my_y - fy) < 7))
        return TR_TICK_OK;
    if (type == 638 || type == 656 || tr_npc_sets_is_town_slime(type)
        || npc->ai[0] == 5.0f)
        return TR_TICK_OK;
    /* Chair scan, NPC.cs 39839-39855: x in [fx-7, fx+7], y from fy+1 down
     * to fy-6. */
    for (i = fx - 7; i <= fx + 7; i++) {
        for (j = fy + 1; j >= fy - 6; j--) {
            int32_t d;
            if (!tile_in(w, i, j))
                return fail_line(sim, "chair scan out of world", 39843);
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
        uint16_t t = tile_type_at(w, bx, by);
        if (t == 497 || t == 15) {
            if (tile_frame_y(w, bx, by) % 40 != 0)
                by--;
            by += 2;
        } else if (t >= 693) {
            return fail_line(sim, "modded chair", 39867);
        }
    }
    if (seat_taken(sim, bx, by))
        return TR_TICK_OK;
    *floor_x = bx;
    *floor_y = by;
    return TR_TICK_OK;
}

/* AI_007_TryForcingSitting. NPC.cs 39881-39926. */
static void try_forcing_sitting(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int32_t hx, int32_t hy)
{
    const tr_world_t *w = &sim->ck->world;
    uint16_t t = tile_type_at(w, hx, hy - 1);
    int flag = !tr_npc_sets_cannot_sit_on_furniture(npc->type)
        && !tr_npc_sets_is_town_slime(npc->type) && npc->ai[0] != 5.0f;
    int32_t px;
    int32_t py;

    if (flag)
        flag = tile_active(w, hx, hy - 1)
            && tr_tile_sets_can_be_sat_on_for_npcs((int32_t)t);
    if (flag) {
        int16_t fy = tile_frame_y(w, hx, hy - 1);
        flag = t != 15 || fy < 1080 || fy > 1098;
    }
    if (flag) {
        sit_point(npc, &px, &py);
        if (seat_taken(sim, px, py))
            flag = 0;
    }
    if (!flag)
        return;
    npc->ai[0] = 5.0f;
    npc->ai[1] = (float)(900 + tr_rng_next_max(&sim->main_rand, 10800, 39910u));
    /* SitDown(new Point(hx, hy - 1)): vanilla Y-1 then hook Y+1. */
    sit_down(npc, w, hx, hy - 1);
    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    npc->local_ai[3] = 0.0f;
    npc->net_update = 1;
}

/* AI_007_AttemptToPlayIdleAnimationsForPets. NPC.cs 42345-42373. */
static void pet_idle(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t chance)
{
    int32_t num = 3;
    int32_t type = npc->type;
    if (!(npc->velocity.x == 0.0f && sim->world.net_mode != 1
          && tr_rng_next_max(&sim->main_rand, chance, 42347u) == 0))
        return;
    if (type == 638)
        num = 2;
    if (tr_npc_sets_is_town_slime(type))
        num = 0;
    npc->ai[0] = (num == 0) ? 20.0f
        : (float)tr_rng_next_range(&sim->main_rand, 20, 20 + num, 42355u);
    npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 300, 42356u));
    if (npc->ai[0] == 20.0f && type == 637)
        npc->ai[1] = (float)(500 + tr_rng_next_max(&sim->main_rand, 200, 42358u));
    if (npc->ai[0] == 21.0f && type == 638)
        npc->ai[1] = (float)(100 + tr_rng_next_max(&sim->main_rand, 100, 42361u));
    if (npc->ai[0] == 22.0f && type == 656)
        npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 200, 42364u));
    if (npc->ai[0] == 20.0f && tr_npc_sets_is_town_slime(type))
        npc->ai[1] = (float)(180 + tr_rng_next_max(&sim->main_rand, 240, 42367u));
    npc->ai[2] = 0.0f;
    npc->local_ai[3] = 0.0f;
    npc->net_update = 1;
}

/* AI_007_TownEntities_GetWalkPrediction. NPC.cs 42279-42341. */
int tr_npc_ai_007_walk_prediction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  int32_t my_tile_x, int32_t home_floor_x,
                                  int can_breathe, int drowning,
                                  int32_t tile_x, int32_t tile_y,
                                  int *keepwalking, int *avoid_falling)
{
    const tr_world_t *w = &sim->ck->world;
    int near_home;
    int j;
    int num = 0;
    int lava = 0;
    int32_t hit_x = 0;
    int32_t hit_y = 0;

    (void)can_breathe;
    *keepwalking = 0;
    *avoid_falling = 1;
    near_home = (my_tile_x >= home_floor_x - 35 && my_tile_x <= home_floor_x + 35);
    if (npc->town_npc && npc->ai[1] < 30.0f) {
        *keepwalking = !tr_npc_ai_007_plot_avoided(sim, npc);
        if (!*keepwalking) {
            /* Hitbox inflated 20 px each side. NPC.cs 42287-42296. */
            int32_t hx = tr_f32_to_i32(npc->position.x) - 20;
            int32_t hy = tr_f32_to_i32(npc->position.y);
            int32_t hw = npc->width + 40;
            int32_t hh = npc->height;
            int32_t i;
            int32_t n = npc_limit(sim);
            for (i = 0; i < n; i++) {
                const tr_tick_npc_t *o = &sim->npcs[i];
                int32_t ox;
                int32_t oy;
                if (!o->active || !o->friendly || i == npc->who_am_i
                    || o->velocity.x != 0.0f)
                    continue;
                ox = tr_f32_to_i32(o->position.x);
                oy = tr_f32_to_i32(o->position.y);
                if (ox < hx + hw && hx < ox + o->width
                    && oy < hy + hh && hy < oy + o->height) {
                    *keepwalking = 1;
                    break;
                }
            }
        }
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
        if (nactive_solid(sim, tile_x, y)) {
            if (num > 0) {
                hit_x = tile_x;
                hit_y = y;
            }
            *avoid_falling = 0;
            break;
        }
    }
    *avoid_falling = *avoid_falling || lava;
    if ((double)num >= ceil((double)((float)npc->height / 16.0f)))
        *avoid_falling = 1;
    if (!*avoid_falling && hit_x != 0 && hit_y != 0) {
        /* p.ToWorldCoordinates(8, 0) + (-width / 2, -height). NPC.cs 42338. */
        float vx = (float)(hit_x * 16) + 8.0f + (float)(-npc->width / 2);
        float vy = (float)(hit_y * 16) + 0.0f + (float)(-npc->height);
        int out = 0;
        int rc = drown_collision(sim, vx, vy, npc->width, npc->height, 0, &out);
        if (rc != TR_TICK_OK)
            return rc;
        *avoid_falling = out;
    }
    return TR_TICK_OK;
}

static void apply_defense(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float *out_num2)
{
    float num2 = 1.0f;
    /* NPC.cs 39977-39982. */
    if (master_mode(sim))
        npc->defense = npc->dryad_ward ? (npc->def_defense + 14) : npc->def_defense;
    else if (expert_mode(sim))
        npc->defense = npc->dryad_ward ? (npc->def_defense + 10) : npc->def_defense;
    else
        npc->defense = npc->dryad_ward ? (npc->def_defense + 6) : npc->def_defense;

    if (is_like_town(npc)) {
        /* NPC.cs 39984-40059. NPCLoader.BuffTownNPC has no mods. */
        if (sim->world.npc_combat_book_was_used) { num2 += 0.2f; npc->defense += 6; }
        if (sim->world.npc_combat_book_volume_two_was_used) { num2 += 0.2f; npc->defense += 6; }
        if (sim->world.npc_downed_boss1) { num2 += 0.1f; npc->defense += 3; }
        if (sim->world.npc_downed_boss2) { num2 += 0.1f; npc->defense += 3; }
        if (sim->world.npc_downed_boss3) { num2 += 0.1f; npc->defense += 3; }
        if (sim->world.npc_downed_queen_bee) { num2 += 0.1f; npc->defense += 3; }
        if (sim->world.hard_mode) { num2 += 0.4f; npc->defense += 12; }
        if (sim->world.npc_downed_queen_slime) { num2 += 0.15f; npc->defense += 6; }
        if (sim->world.npc_downed_mech_boss1) { num2 += 0.15f; npc->defense += 6; }
        if (sim->world.npc_downed_mech_boss2) { num2 += 0.15f; npc->defense += 6; }
        if (sim->world.npc_downed_mech_boss3) { num2 += 0.15f; npc->defense += 6; }
        if (sim->world.npc_downed_plant_boss) { num2 += 0.15f; npc->defense += 8; }
        if (sim->world.npc_downed_empress_of_light) { num2 += 0.15f; npc->defense += 8; }
        if (sim->world.npc_downed_golem_boss) { num2 += 0.15f; npc->defense += 8; }
        if (sim->world.npc_downed_ancient_cultist) { num2 += 0.15f; npc->defense += 8; }
    }
    *out_num2 = num2;
}

/* Collision.StepDown, gravDir 1, waterWalk false. Collision.cs 2536-2586. */
static void step_down(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w = &sim->ck->world;
    float vx = npc->position.x + npc->velocity.x;
    float vy = (float)floor((double)((npc->position.y + (float)npc->height) / 16.0f))
        * 16.0f - (float)npc->height;
    int32_t x0 = tr_f32_to_i32(vx / 16.0f);
    int32_t x1 = tr_f32_to_i32((vx + (float)npc->width) / 16.0f);
    int32_t y0 = tr_f32_to_i32((vy + (float)npc->height + 4.0f) / 16.0f);
    int32_t num4 = npc->height / 16 + ((npc->height % 16 != 0) ? 1 : 0);
    float num5 = (float)((y0 + num4) * 16);
    float num6 = sim->world.bottom_world / 16.0f - 42.0f;
    float num10;
    int32_t i;
    int32_t j;

    for (i = x0; i <= x1; i++) {
        for (j = y0; j <= y0 + 1; j++) {
            uint16_t t;
            if (!in_world(sim, i, j, 1))
                continue;
            t = tile_type_at(w, i, j);
            if ((float)j >= num6
                || (tile_nactive(w, i, j) && (msolid(sim, t) || msolid_top(sim, t)))) {
                int32_t num9 = j * 16;
                float r1x = (float)(i * 16);
                float r1y = (float)(j * 16 - 17);
                if (tile_half(w, i, j))
                    num9 += 8;
                /* Utils.FloatIntersect(i*16, j*16-17, 16, 16, position, w, h). */
                if (!(r1x > npc->position.x + (float)npc->width
                      || r1y > npc->position.y + (float)npc->height
                      || r1x + 16.0f < npc->position.x
                      || r1y + 16.0f < npc->position.y)
                    && (float)num9 < num5)
                    num5 = (float)num9;
            }
        }
    }
    num10 = num5 - (npc->position.y + (float)npc->height);
    if (num10 > 7.0f && num10 < 17.0f) {
        npc->step_speed = 1.5f;
        if (num10 > 9.0f)
            npc->step_speed = 2.5f;
        npc->gfx_off_y += npc->position.y + (float)npc->height - num5;
        npc->position.y = num5 - (float)npc->height;
    }
}

/* Collision.StepUp, gravDir 1, specialChecksMode 1. Collision.cs 2588-2667. */
static void step_up(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int holds_matching)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num = 0;
    float vx;
    float vy = npc->position.y;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int flag = 1;
    int flag2;
    int flag3;
    int flag4;
    int flag5 = 1;
    float cx = npc_center_x(npc);
    uint16_t t;
    uint16_t t2;

    if (npc->velocity.x < 0.0f)
        num = -1;
    if (npc->velocity.x > 0.0f)
        num = 1;
    vx = npc->position.x + npc->velocity.x;
    num2 = tr_f32_to_i32((vx + (float)(npc->width / 2)
                          + (float)((npc->width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f32_to_i32((vy + (float)npc->height - 1.0f) / 16.0f);
    num4 = npc->height / 16 + ((npc->height % 16 != 0) ? 1 : 0);
    /* Main.tile[num2, num3] == null only off the array. */
    if (!tile_in(w, num2, num3))
        return;
    for (i = 1; i < num4 + 2; i++) {
        if (!in_world(sim, num2, num3 - i, 0))
            return;
    }
    if (!in_world(sim, num2 - num, num3 - num4, 0))
        return;
    for (j = 2; j < num4 + 1; j++) {
        if (!in_world(sim, num2, num3 - j, 0))
            return;
        t = tile_type_at(w, num2, num3 - j);
        flag = flag && (!tile_nactive(w, num2, num3 - j) || !msolid(sim, t)
                        || msolid_top(sim, t));
    }
    t = tile_type_at(w, num2 - num, num3 - num4);
    flag2 = !tile_nactive(w, num2 - num, num3 - num4) || !msolid(sim, t)
        || msolid_top(sim, t);

    t = tile_type_at(w, num2, num3 - 1);
    t2 = tile_type_at(w, num2, num3 - (num4 + 1));
    flag3 = !tile_nactive(w, num2, num3 - 1) || !msolid(sim, t) || msolid_top(sim, t)
        || (tile_slope(w, num2, num3 - 1) == 1 && cx > (float)(num2 * 16))
        || (tile_slope(w, num2, num3 - 1) == 2 && cx < (float)(num2 * 16 + 16))
        || (tile_half(w, num2, num3 - 1)
            && (!tile_nactive(w, num2, num3 - (num4 + 1)) || !msolid(sim, t2)
                || msolid_top(sim, t2)));
    t = tile_type_at(w, num2, num3);
    t2 = tile_type_at(w, num2, num3 - 1);
    flag5 = !tr_tile_sets_ignored_by_npc_step_up((int32_t)t);
    {
        int s = tile_slope(w, num2, num3);
        int top = tile_top_slope(w, num2, num3);
        flag4 = (tile_nactive(w, num2, num3)
                 && (!top || (s == 1 && cx < (float)(num2 * 16))
                     || (s == 2 && cx > (float)(num2 * 16 + 16)))
                 && (!top || npc->position.y + (float)npc->height > (float)(num3 * 16))
                 && ((msolid(sim, t) && !msolid_top(sim, t))
                     || (holds_matching
                         && ((msolid_top(sim, t) && tile_frame_y(w, num2, num3) == 0)
                             || tr_tile_sets_platforms((int32_t)t))
                         && (!msolid(sim, t2) || !tile_nactive(w, num2, num3 - 1))
                         && flag5)))
            || (tile_half(w, num2, num3 - 1) && tile_nactive(w, num2, num3 - 1));
        flag4 = flag4 && (!msolid_top(sim, t) || !msolid_top(sim, t2));
    }
    if (!((float)(num2 * 16) < vx + (float)npc->width)
        || !((float)(num2 * 16 + 16) > vx))
        return;
    if (!(flag4 && flag3 && flag && flag2))
        return;
    {
        float num5 = (float)(num3 * 16);
        float num6;
        if (tile_half(w, num2, num3 - 1))
            num5 -= 8.0f;
        else if (tile_half(w, num2, num3))
            num5 += 8.0f;
        if (!(num5 < vy + (float)npc->height))
            return;
        num6 = vy + (float)npc->height - num5;
        if ((double)num6 <= 16.1) {
            npc->gfx_off_y += npc->position.y + (float)npc->height - num5;
            npc->position.y = num5 - (float)npc->height;
            if (num6 < 9.0f)
                npc->step_speed = 1.0f;
            else
                npc->step_speed = 2.0f;
        }
    }
}

/* ParticleOrchestrator spawns the shimmer state reaches. They run in
 * SpawnParticlesDirect (netMode != 2) and draw Main.rand; the particles are
 * presentation (ParticleOrchestrator.cs 57-60). */
static void shimmer_sparkles(tr_tick_sim_t *sim, uint32_t site)
{
    /* Spawn_ShimmerTownNPC / Spawn_ShimmerTownNPCSend loop: Next(20, 40),
     * NextFloat (hue), NextVector2FromRectangle, Scale (2), the second
     * sparkle's NextVector2FromRectangle. ParticleOrchestrator.cs 1269-1340. */
    int32_t k;
    for (k = 0; k < 20; k++) {
        (void)tr_rng_next_range(&sim->main_rand, 20, 40, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
        (void)tr_rng_next_double(&sim->main_rand, site);
    }
}

static int shimmer_town_npc_burst(tr_tick_sim_t *sim, float cx, float cy)
{
    /* Spawn_ShimmerTownNPC: the sparkles, then 20 dust 308 in
     * CenteredRectangle(center, 30x60) with a Next(6) colour. */
    static const uint8_t k_col[4][3] = {
        { 255, 255, 210 }, { 190, 245, 255 }, { 255, 150, 255 }, { 190, 175, 255 }
    };
    float rx = (float)(int32_t)(cx - 15.0f), ry = (float)(int32_t)(cy - 30.0f);
    int32_t k;
    int rc;

    if (sim->world.net_mode == 2 || tr_tick_particle_server(sim))
        return TR_TICK_OK;
    shimmer_sparkles(sim, 1301u);
    for (k = 0; k < 20; k++) {
        int32_t ds = 6000, c;
        rc = tr_npc_dust_new(sim, rx, ry, 30, 60, 308, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -8.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        c = tr_rng_next_max(&sim->main_rand, 6, 1306u);
        if (c > 3)
            c = 3;
        rc = tr_npc_dust_set_color(sim, ds, "color", k_col[c][0], k_col[c][1], k_col[c][2], 255);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* ShimmerHelper.IsSpotShimmerFree. ShimmerHelper.cs 57-69. */
static int spot_shimmer_free(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, float x, float y,
                             int allow_top, int *out)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    ctx.tile_solid = sim->world.tile_solid;
    ctx.tile_solid_top = sim->world.tile_solid_top;
    *out = 0;
    p.x = x;
    p.y = y;
    if (tr_collision_solid_collision(&ctx, p, npc->width, npc->height))
        return TR_TICK_OK;
    p.y = y + (float)npc->height;
    if (!tr_collision_solid_collision_top(&ctx, p, npc->width, 100, allow_top))
        return TR_TICK_OK;
    p.y = y;
    if (tr_tick_wet_collision(sim, p, npc->width, npc->height + 100)
        && sim->world.collision_shimmer)
        return TR_TICK_OK;
    *out = 1;
    return TR_TICK_OK;
}

/* ShimmerHelper.FindSpotWithoutShimmer. ShimmerHelper.cs 9-55. */
static int find_spot_without_shimmer(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                     int32_t sx, int32_t sy, int32_t expand, int allow_top,
                                     int *found, float *ox, float *oy)
{
    float dx = (float)(-(npc->width / 2));
    float dy = (float)(-npc->height);
    int32_t i, k;
    int ok;
    int rc;

    *found = 0;
    for (k = 0; k < 2; k++) {
        for (i = 0; i < expand; i++) {
            /* Pass 0: rows startY -/+ expand, columns startX -/+ i;
             * pass 1: columns startX -/+ expand, rows startY -/+ i. */
            int32_t cand[4][2];
            int32_t c;
            if (k == 0) {
                cand[0][0] = sx - i; cand[0][1] = sy - expand;
                cand[1][0] = sx + i; cand[1][1] = sy - expand;
                cand[2][0] = sx - i; cand[2][1] = sy + expand;
                cand[3][0] = sx + i; cand[3][1] = sy + expand;
            } else {
                cand[0][0] = sx - expand; cand[0][1] = sy - i;
                cand[1][0] = sx + expand; cand[1][1] = sy - i;
                cand[2][0] = sx - expand; cand[2][1] = sy + i;
                cand[3][0] = sx + expand; cand[3][1] = sy + i;
            }
            for (c = 0; c < 4; c++) {
                float px = (float)(cand[c][0] * 16) + dx;
                float py = (float)(cand[c][1] * 16) + dy;
                rc = spot_shimmer_free(sim, npc, px, py, allow_top, &ok);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ok) {
                    *found = 1;
                    *ox = px;
                    *oy = py;
                    return TR_TICK_OK;
                }
            }
        }
    }
    return TR_TICK_OK;
}

/* AI_007_TownEntities_Shimmer_TeleportToLandingSpot and
 * ScanForBestSpotToLandOn. NPC.cs 42178-42241. */
static int shimmer_teleport_to_landing_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t px = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
    int32_t py = tr_f32_to_i32(npc->position.y / 16.0f);
    int flag = npc->homeless && (npc->home_tile_x == -1 || npc->home_tile_y == -1);
    int has_home = npc->home_tile_x != -1 && npc->home_tile_y != -1;
    int found = 0;
    float rx = 0.0f, ry = 0.0f;
    int32_t i;
    int rc;

    for (i = 1; i < 30 && !found; i += 2) {
        rc = find_spot_without_shimmer(sim, npc, px, py, i, flag, &found, &rx, &ry);
        if (rc != TR_TICK_OK) return rc;
    }
    for (i = 1; i < 30 && !found && has_home; i += 2) {
        rc = find_spot_without_shimmer(sim, npc, npc->home_tile_x, npc->home_tile_y, i, flag,
                                       &found, &rx, &ry);
        if (rc != TR_TICK_OK) return rc;
    }
    if (!found) {
        int32_t n2 = flag ? 30 : 0;
        for (i = n2; i < 30 && !found; i += 2) {
            rc = find_spot_without_shimmer(sim, npc, px, py, i, 1, &found, &rx, &ry);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    for (i = 30; i < 60 && !found && has_home; i += 2) {
        rc = find_spot_without_shimmer(sim, npc, npc->home_tile_x, npc->home_tile_y, i, 1,
                                       &found, &rx, &ry);
        if (rc != TR_TICK_OK) return rc;
    }
    if (found) {
        float mx = rx - npc->position.x;
        float my = ry - npc->position.y;

        npc->position.x = rx;
        npc->position.y = ry;
        if ((float)sqrt((double)(mx * mx + my * my)) >= 560.0f) {
            /* BroadcastParticleSpawn(ShimmerTownNPCSend) loops back. */
            npc->ai[2] = 30.0f;
            if (sim->world.net_mode != 2 && !tr_tick_particle_server(sim))
                shimmer_sparkles(sim, 1272u);
        }
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static float lerp_value01(float from, float to, float v)
{
    /* Utils.GetLerpValue(clamped: true). */
    if (from < to) {
        if (v < from) return 0.0f;
        if (v > to) return 1.0f;
    } else {
        if (v < to) return 1.0f;
        if (v > from) return 0.0f;
    }
    return (v - from) / (to - from);
}

static float remap(float v, float f0, float f1, float t0, float t1)
{
    /* Utils.Remap: MathHelper.Lerp(toMin, toMax, GetLerpValue). */
    return t0 + (t1 - t0) * lerp_value01(f0, f1, v);
}

/* The town NPC shimmer state, ai[0] == 25. NPC.cs 40122-40195. */
static int shimmer_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num5;
    int32_t hx, hy, hw, hh;
    int rc;

    npc->dont_take_damage = 1;
    if (npc->ai[1] == 0.0f)
        npc->velocity.x = 0.0f;
    npc->shimmer_wet = 0;
    npc->wet = 0;
    npc->lava_wet = 0;
    npc->honey_wet = 0;
    if (npc->ai[1] == 0.0f && npc->ai[2] < 1.0f) {
        rc = shimmer_teleport_to_landing_spot(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }
    if (npc->ai[2] > 0.0f) {
        npc->ai[2] -= 1.0f;
        if (npc->ai[2] <= 0.0f)
            npc->ai[1] = 1.0f;
        return TR_TICK_OK;
    }
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= 30.0f) {
        tr_vec2_t p;
        p.x = npc->position.x;
        p.y = npc->position.y;
        if (!tr_tick_wet_collision(sim, p, npc->width, npc->height)) {
            float t = npc->shimmer_transparency - 1.0f / 60.0f;
            npc->shimmer_transparency = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        } else {
            npc->ai[1] = 30.0f;
        }
        npc->velocity.x = 0.0f;
        npc->velocity.y = -4.0f * npc->shimmer_transparency;
    }
    hx = (int32_t)npc->position.x;
    hy = (int32_t)npc->position.y + 20;
    hw = npc->width;
    hh = npc->height - 20;
    num5 = (float)tr_rng_next_double(&sim->main_rand, 40144u) * 2.0f - 1.0f;
    {
        /* Lighting.AddLight(Center, hslToRgb(...) * Remap(ai[1], 30, 90, 0, 0.7)).
         * NPC.cs 40159. */
        tr_light_vec3_t c;
        float m = remap(npc->ai[1], 30.0f, 90.0f, 0.0f, 0.7f);
        tr_light_hsl_to_rgb(fmodf((float)sim->world.time_for_visual_effects / 360.0f, 1.0f),
                            0.6f, 0.65f, &c);
        rc = tr_light_add_pos(sim, npc->position.x + (float)(npc->width / 2),
                              npc->position.y + (float)(npc->height / 2), c.x * m, c.y * m,
                              c.z * m);
        if (rc != TR_TICK_OK) return rc;
    }
    if ((float)tr_rng_next_double(&sim->main_rand, 40146u)
        > remap(npc->ai[1], 30.0f, 60.0f, 1.0f, 0.5f)) {
        /* Dust.NewDustPerfect(NextVector2FromRectangle(hitbox)
         * + NextVector2Circular(8, 0) + (0, 4), 309, (0, -2).RotatedBy(num5 *
         * 2pi * 0.11), 0, default, 1.7 - |num5| * 1.3). NPC.cs 40146-40147. */
        float rx = (float)hx + (float)tr_rng_next_double(&sim->main_rand, 40147u) * (float)hw;
        float ry = (float)hy + (float)tr_rng_next_double(&sim->main_rand, 40147u) * (float)hh;
        float rot = 6.28318548f * (float)tr_rng_next_double(&sim->main_rand, 40147u);
        float ux = (float)cos((double)rot), uy = (float)sin((double)rot);
        float f = (float)tr_rng_next_double(&sim->main_rand, 40147u);
        float px = rx + ux * 8.0f * f + 0.0f;
        float py = ry + uy * 0.0f * f + 4.0f;
        double ang = (double)(num5 * 6.28318548f * 0.11f);
        float cs = (float)cos(ang), sn = (float)sin(ang);
        float vx = 0.0f + (0.0f * cs - -2.0f * sn);
        float vy = 0.0f + (0.0f * sn + -2.0f * cs);
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, px, py, 0, 0, 309, 0.0f, 0.0f, 0, 0, 0, 0, 0,
                             1.7f - fabsf(num5) * 1.3f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
        if (rc != TR_TICK_OK) return rc;
    }
    if (npc->ai[1] > 60.0f && tr_rng_next_max(&sim->main_rand, 15, 40150u) == 0) {
        /* RequestParticleSpawn(clientOnly) is presentation; its arguments
         * draw NextVector2FromRectangle, Next(2) and NextFloat. 40151-40157. */
        int32_t k;
        for (k = 0; k < 3; k++) {
            (void)tr_rng_next_double(&sim->main_rand, 40152u);
            (void)tr_rng_next_double(&sim->main_rand, 40152u);
            (void)tr_rng_next_max(&sim->main_rand, 2, 40155u);
            (void)tr_rng_next_double(&sim->main_rand, 40155u);
            if (sim->world.net_mode != 2 && !tr_tick_particle_server(sim)) {
                /* Spawn_ShimmerBlock: hue, rotation, scale. 302-307. */
                (void)tr_rng_next_double(&sim->main_rand, 302u);
                (void)tr_rng_next_double(&sim->main_rand, 306u);
                (void)tr_rng_next_double(&sim->main_rand, 307u);
            }
        }
    }
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK) return rc;
    if (npc->ai[1] >= 75.0f && npc->shimmer_transparency <= 0.0f && sim->world.net_mode != 1) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->velocity.x = 0.0f;
        npc->velocity.y = -4.0f;
        npc->local_ai[0] = 0.0f;
        npc->local_ai[1] = 0.0f;
        npc->local_ai[2] = 0.0f;
        npc->local_ai[3] = 0.0f;
        npc->net_update = 1;
        npc->town_npc_variation_index = npc->town_npc_variation_index != 1 ? 1 : 0;
        rc = tr_npc_teleport(sim, npc, npc->position.x, npc->position.y, 12, 0);
        if (rc != TR_TICK_OK) return rc;
        /* BroadcastParticleSpawn(ShimmerTownNPC, Center) loops back. */
        rc = shimmer_town_npc_burst(sim, npc->position.x + (float)(npc->width / 2),
                                    npc->position.y + (float)(npc->height / 2));
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}

/* AI_007_TownEntities_TeleportToHome. NPC.cs 42243-42277. */
static int teleport_to_home(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            int32_t hx, int32_t hy)
{
    static const int32_t k_off[3] = { 0, -1, 1 };
    int i;
    for (i = 0; i < 3; i++) {
        int32_t num2 = hx + k_off[i];
        int solid = 0;
        if (npc->type != 37) {
            int rc = solid_tiles(sim, num2 - 1, num2 + 1, hy - 3, hy - 1, &solid);
            if (rc != TR_TICK_OK) return rc;
        }
        if (npc->type == 37 || !solid) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->position.x = (float)(num2 * 16 + 8 - npc->width / 2);
            npc->position.y = (float)(hy * 16 - npc->height) - 0.1f;
            npc->net_update = 1;
            try_forcing_sitting(sim, npc, hx, hy);
            return TR_TICK_OK;
        }
    }
    /* NPC.cs 42273-42276: no free spot, so homeless and QuickFindHome. */
    npc->homeless = 1;
    return tr_world_quick_find_home(sim, npc->who_am_i);
}

typedef struct {
    int flag;   /* rain / night / eclipse / slime rain */
    int flag3;  /* a player talks to this NPC */
    int flag5;  /* mouse / rat */
    int flag6;  /* goldfish walkers */
    int flag7;  /* frogs */
    int flag8;  /* town slime */
    int flag9;
    int flag13; /* hostile in range */
    int32_t num6;
    int32_t num7;
    int32_t floor_x;
    int32_t floor_y;
} ai7_ctx_t;

/* ai[0] == 0, idle. NPC.cs 40435-40563. */
static int state_idle(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const ai7_ctx_t *c)
{
    int32_t type = npc->type;
    int32_t num16 = (type == 638) ? 60 : 120;
    int critter = tr_npc_sets_town_critter(type);
    int rc;

    if (npc->local_ai[3] > 0.0f)
        npc->local_ai[3] -= 1.0f;

    if ((c->flag7 || c->flag8) && npc->wet) {
        npc->ai[0] = 1.0f;
        npc->ai[1] = (float)(200 + tr_rng_next_range(&sim->main_rand, 500, 700, 40446u));
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = 0.0f;
        npc->net_update = 1;
    } else if (c->flag && !c->flag3 && !critter) {
        if (sim->world.net_mode != 1) {
            if (c->num6 == c->floor_x && c->num7 == c->floor_y) {
                if (npc->velocity.x != 0.0f)
                    npc->net_update = 1;
                if (npc->velocity.x > 0.1f) {
                    npc->velocity.x -= 0.1f;
                } else if (npc->velocity.x < -0.1f) {
                    npc->velocity.x += 0.1f;
                } else {
                    npc->velocity.x = 0.0f;
                    try_forcing_sitting(sim, npc, c->floor_x, c->floor_y);
                }
                if (tr_npc_sets_is_town_pet(type))
                    pet_idle(sim, npc, num16 * 4);
            } else {
                npc->direction = (c->num6 > c->floor_x) ? -1 : 1;
                npc->ai[0] = 1.0f;
                npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 200, 40478u));
                npc->ai[2] = 0.0f;
                npc->local_ai[3] = 0.0f;
                npc->net_update = 1;
            }
        }
    } else {
        if (c->flag5)
            npc->velocity.x *= 0.5f;
        if (npc->velocity.x > 0.1f)
            npc->velocity.x -= 0.1f;
        else if (npc->velocity.x < -0.1f)
            npc->velocity.x += 0.1f;
        else
            npc->velocity.x = 0.0f;

        if (sim->world.net_mode != 1) {
            int flag16 = 1;
            int keep = 0;
            int avoid = 0;
            int32_t tile_x2;
            int32_t tile_y2;

            if (!c->flag3 && tr_npc_sets_is_town_pet(type) && npc->ai[1] >= 100.0f
                && npc->ai[1] <= 150.0f)
                pet_idle(sim, npc, num16);
            if (npc->ai[1] > 0.0f)
                npc->ai[1] -= 1.0f;
            tile_x2 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                                     + (float)(15 * npc->direction)) / 16.0f);
            tile_y2 = tr_f32_to_i32((npc->position.y + (float)npc->height - 16.0f)
                                    / 16.0f);
            rc = tr_npc_ai_007_walk_prediction(sim, npc, c->num6, c->floor_x, c->flag9,
                                               npc->wet && !c->flag9, tile_x2, tile_y2,
                                               &keep, &avoid);
            if (rc != TR_TICK_OK) return rc;
            if (npc->wet && !c->flag9) {
                int drowning3 = 0;
                rc = drown_collision(sim, npc->position.x, npc->position.y,
                                     npc->width, npc->height, 1, &drowning3);
                if (rc != TR_TICK_OK) return rc;
                /* AI_007_TownEntities_CheckIfWillDrown returns its argument. */
                if (drowning3) {
                    npc->ai[0] = 1.0f;
                    npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 300, 40512u));
                    npc->ai[2] = 0.0f;
                    if (critter)
                        npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 200, 400, 40515u);
                    npc->local_ai[3] = 0.0f;
                    npc->net_update = 1;
                }
            }
            if (avoid)
                flag16 = 0;
            if (npc->ai[1] <= 0.0f) {
                if (flag16 && !avoid) {
                    npc->ai[0] = 1.0f;
                    npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 300, 40528u));
                    npc->ai[2] = 0.0f;
                    if (critter)
                        npc->ai[1] += (float)tr_rng_next_range(&sim->main_rand, 200, 400, 40531u);
                    npc->local_ai[3] = 0.0f;
                    npc->net_update = 1;
                } else {
                    npc->direction *= -1;
                    npc->ai[1] = (float)(60 + tr_rng_next_max(&sim->main_rand, 120, 40538u));
                    npc->net_update = 1;
                }
            }
        }
    }

    if (sim->world.net_mode != 1
        && (!c->flag || in_good_rest(sim, npc, c->num6, c->num7, c->floor_x, c->floor_y))) {
        if (c->num6 < c->floor_x - 25 || c->num6 > c->floor_x + 25) {
            if (npc->local_ai[3] == 0.0f) {
                if (c->num6 < c->floor_x - 50 && npc->direction == -1) {
                    npc->direction = 1;
                    npc->net_update = 1;
                } else if (c->num6 > c->floor_x + 50 && npc->direction == 1) {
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
    return TR_TICK_OK;
}

/* ai[0] == 1, walking. NPC.cs 40565-40924. */
static int state_walk(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const ai7_ctx_t *c)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t type = npc->type;
    int critter = tr_npc_sets_town_critter(type);
    int flag11 = c->flag8;
    int flag12 = c->flag8;
    int flag17 = 0;
    int flag18;
    float num17;
    float num18;
    int rc;

    if (sim->world.net_mode != 1 && c->flag
        && in_good_rest(sim, npc, c->num6, c->num7, c->floor_x, c->floor_y) && !critter) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 200, 40568u));
        npc->local_ai[3] = 60.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    if (!c->flag9) {
        rc = drown_collision(sim, npc->position.x, npc->position.y, npc->width,
                             npc->height, 1, &flag17);
        if (rc != TR_TICK_OK) return rc;
    }
    if (!flag17) {
        uint16_t tt = tile_type_at(w, c->num6, c->num7);
        int dungeon = (tt < 699 && sim->world.tile_dungeon[tt]) ? 1 : 0;
        if (sim->world.net_mode != 1 && !npc->homeless && !dungeon
            && (c->num6 < c->floor_x - 35 || c->num6 > c->floor_x + 35)) {
            if (npc->position.x < (float)(c->floor_x * 16) && npc->direction == -1)
                npc->ai[1] -= 5.0f;
            else if (npc->position.x > (float)(c->floor_x * 16) && npc->direction == 1)
                npc->ai[1] -= 5.0f;
        }
        npc->ai[1] -= 1.0f;
    }
    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = (float)(300 + tr_rng_next_max(&sim->main_rand, 300, 40587u));
        npc->ai[2] = 0.0f;
        if (critter)
            npc->ai[1] -= (float)tr_rng_next_max(&sim->main_rand, 100, 40590u);
        else
            npc->ai[1] += (float)tr_rng_next_max(&sim->main_rand, 900, 40592u);
        npc->local_ai[3] = 60.0f;
        npc->net_update = 1;
    }

    if (npc->close_door) {
        float tx = (npc->position.x + (float)(npc->width / 2)) / 16.0f;
        if (tx > (float)(npc->door_x + 2) || tx < (float)(npc->door_x - 2)) {
            /* NPC.cs 40597-40626. TileLoader.CloseDoorID >= 0 only for
             * vanilla open doors (type 11). */
            uint16_t dt = tile_type_at(w, npc->door_x, npc->door_y);
            float ty = (npc->position.y + (float)(npc->height / 2)) / 16.0f;
            if (dt == 11) {
                int closed = 0;
                rc = tr_world_close_door(sim, npc->door_x, npc->door_y, 0, &closed);
                if (rc != TR_TICK_OK) return rc;
                if (closed)
                    npc->close_door = 0;
                if (tx > (float)(npc->door_x + 4) || tx < (float)(npc->door_x - 4)
                    || ty > (float)(npc->door_y + 4) || ty < (float)(npc->door_y - 4))
                    npc->close_door = 0;
            } else if (dt == 389) {
                /* Tall gate. NPC.cs 40613-40620. */
                int sh = 0;
                rc = tr_world_shift_tall_gate(sim, npc->door_x, npc->door_y, 1, 0, &sh);
                if (rc != TR_TICK_OK) return rc;
                if (sh)
                    npc->close_door = 0;
                if (tx > (float)(npc->door_x + 4) || tx < (float)(npc->door_x - 4)
                    || ty > (float)(npc->door_y + 4) || ty < (float)(npc->door_y - 4))
                    npc->close_door = 0;
            } else {
                npc->close_door = 0;
            }
        }
    }

    num17 = 1.0f;
    num18 = 0.07f;
    if (type == 614 && c->flag13) {
        num17 = 1.5f;
        num18 = 0.1f;
    } else if (type == 299 || type == 539 || type == 538
               || (type >= 639 && type <= 645)) {
        num17 = 1.5f;
    } else if (c->flag6) {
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
    if (c->flag5) {
        num17 = 2.0f;
        num18 = 1.0f;
    }
    if (npc->friendly && (c->flag13 || flag17)) {
        float num19;
        num17 = 1.5f;
        num19 = 1.0f - (float)npc->life / (float)npc->life_max;
        num17 += num19 * 0.9f;
        num18 = 0.1f;
    }
    if (flag11 && npc->wet) {
        num17 = 2.0f;
        num18 = 0.2f;
    }

    if (c->flag7 && npc->wet) {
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
        step_down(sim, npc);
    if (npc->velocity.y >= 0.0f)
        step_up(sim, npc, flag18);

    if (npc->velocity.y == 0.0f) {
        int32_t num20 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)
                                       + (float)(15 * npc->direction)) / 16.0f);
        int32_t num21 = tr_f32_to_i32((npc->position.y + (float)npc->height - 16.0f)
                                      / 16.0f);
        int32_t num22 = 180;
        int keep3 = 0;
        int avoid3 = 0;
        int flag19 = 0;
        int flag20 = 0;
        int flag21;
        uint16_t t3;
        uint16_t t4;
        uint16_t t5;

        rc = tr_npc_ai_007_walk_prediction(sim, npc, c->num6, c->floor_x, c->flag9,
                                           flag17, num20, num21, &keep3, &avoid3);
        if (rc != TR_TICK_OK) return rc;
        if (npc->wet && !c->flag9 && npc->town_npc) {
            flag20 = flag17;
            if (flag20 && npc->local_ai[3] <= 0.0f) {
                /* Swim jump out of deep water. NPC.cs 40713-40728. */
                int32_t num23 = 0;
                int32_t n;
                float num25;

                avoid3 = 1;
                npc->local_ai[3] = (float)num22;
                for (n = 0; n <= 10 && tile_liquid(w, num20 - npc->direction, num21 - n) != 0; n++)
                    num23++;
                num25 = (float)sqrt((double)((float)(num23 * 16 + 16) * 2.0f * 0.3f));
                if (num25 > 26.0f)
                    num25 = 26.0f;
                npc->velocity.y = 0.0f - num25;
                npc->local_ai[3] = npc->position.x;
                flag19 = 1;
            }
        }
        if (avoid3 && !flag19) {
            int32_t num26 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2))
                                          / 16.0f);
            int32_t num27 = 0;
            int32_t k;
            for (k = -1; k <= 1; k++) {
                if (nactive_solid(sim, num26 + k, num21 + 1))
                    num27++;
            }
            if (num27 <= 2) {
                if (npc->velocity.x != 0.0f)
                    npc->net_update = 1;
                keep3 = 0;
                avoid3 = 0;
                npc->ai[0] = 0.0f;
                npc->ai[1] = (float)(50 + tr_rng_next_max(&sim->main_rand, 50, 40746u));
                npc->ai[2] = 0.0f;
                npc->local_ai[3] = 40.0f;
            }
        }
        if (npc->position.x == npc->local_ai[3] && !flag19) {
            npc->direction *= -1;
            npc->net_update = 1;
            npc->local_ai[3] = (float)num22;
        }
        if (flag17 && !flag19) {
            if (npc->local_ai[3] > (float)num22)
                npc->local_ai[3] = (float)num22;
            if (npc->local_ai[3] > 0.0f)
                npc->local_ai[3] -= 1.0f;
        } else {
            npc->local_ai[3] = -1.0f;
        }

        t3 = tile_type_at(w, num20, num21);
        t4 = tile_type_at(w, num20, num21 - 1);
        t5 = tile_type_at(w, num20, num21 - 2);
        flag21 = npc->height / 16 < 3;
        /* TileLoader.IsClosedDoor: vanilla closed doors are type 10. */
        if ((npc->town_npc || tr_npc_sets_allow_door_interaction(type))
            && tile_nactive(w, num20, num21 - 2) && (t5 == 10 || t5 == 388)
            && (tr_rng_next_max(&sim->main_rand, 10, 40777u) == 0 || c->flag)) {
            /* NPC.cs 40778-40810. */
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
                } else {
                    /* NPC.cs 40797-40808: ShiftTallGate(closing: false); it is
                     * false for a closed door (type 10). */
                    int sh = 0;
                    if (t5 == 388) {
                        rc = tr_world_shift_tall_gate(sim, num20, num21 - 2, 0, 0, &sh);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (sh) {
                        npc->close_door = 1;
                        npc->door_x = num20;
                        npc->door_y = num21 - 2;
                        npc->net_update = 1;
                        npc->ai[1] += 80.0f;
                    } else {
                        npc->direction *= -1;
                        npc->net_update = 1;
                    }
                }
            }
        } else {
            if ((npc->velocity.x < 0.0f && npc->direction == -1)
                || (npc->velocity.x > 0.0f && npc->direction == 1)) {
                int flag22 = 0;
                int flag23 = 0;
                int solid = 0;
                int solid2 = 0;
                if (nactive_full_solid(sim, num20, num21 - 2)
                    && (!flag21 || nactive_full_solid(sim, num20, num21 - 1))) {
                    rc = solid_tiles_versatile(sim, num20 - npc->direction * 2,
                                               num20 - npc->direction, num21 - 5,
                                               num21 - 1, &solid);
                    if (rc != TR_TICK_OK) return rc;
                    if (!solid) {
                        rc = solid_tiles(sim, num20, num20, num21 - 5, num21 - 3, &solid2);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (!solid && !solid2) {
                        npc->velocity.y = -6.0f;
                        npc->net_update = 1;
                    } else if (c->flag5) {
                        if (solid_tile(sim,
                                       tr_f32_to_i32(npc_center_x(npc) / 16.0f) + npc->direction,
                                       tr_f32_to_i32(npc_center_y(npc) / 16.0f))) {
                            npc->direction *= -1;
                            npc->velocity.x *= 0.0f;
                            npc->net_update = 1;
                        }
                    } else if (c->flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else if (!flag20) {
                        flag22 = 1;
                    }
                } else if (nactive_full_solid(sim, num20, num21 - 1)) {
                    rc = solid_tiles_versatile(sim, num20 - npc->direction * 2,
                                               num20 - npc->direction, num21 - 4,
                                               num21 - 1, &solid);
                    if (rc != TR_TICK_OK) return rc;
                    if (!solid) {
                        rc = solid_tiles(sim, num20, num20, num21 - 4, num21 - 2, &solid2);
                        if (rc != TR_TICK_OK) return rc;
                    }
                    if (!solid && !solid2) {
                        npc->velocity.y = -5.0f;
                        npc->net_update = 1;
                    } else if (c->flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else {
                        flag22 = 1;
                    }
                } else if (npc->position.y + (float)npc->height - (float)(num21 * 16) > 20.0f
                           && tile_nactive(w, num20, num21) && msolid(sim, t3)
                           && !tile_top_slope(w, num20, num21)) {
                    rc = solid_tiles_versatile(sim, num20 - npc->direction * 2, num20,
                                               num21 - 3, num21 - 1, &solid);
                    if (rc != TR_TICK_OK) return rc;
                    if (!solid) {
                        npc->velocity.y = -4.4f;
                        npc->net_update = 1;
                    } else if (c->flag13) {
                        flag23 = 1;
                        flag22 = 1;
                    } else {
                        flag22 = 1;
                    }
                } else if (avoid3) {
                    if (!flag20)
                        flag22 = 1;
                    if (c->flag13)
                        flag23 = 1;
                } else if (flag12) {
                    rc = solid_tiles_versatile(sim, num20 - npc->direction * 2,
                                               num20 - npc->direction, num21 - 2,
                                               num21 - 1, &solid);
                    if (rc != TR_TICK_OK) return rc;
                    if (!solid) {
                        npc->velocity.y = -5.0f;
                        npc->net_update = 1;
                    }
                }
                (void)t4;
                if (flag23) {
                    keep3 = 0;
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
                if (keep3) {
                    npc->ai[1] = 90.0f;
                    npc->net_update = 1;
                }
                if (npc->velocity.y < 0.0f)
                    npc->local_ai[3] = npc->position.x;
            }
            if (npc->velocity.y < 0.0f && npc->wet)
                npc->velocity.y *= 1.2f;
            if (npc->velocity.y < 0.0f && critter && !c->flag5)
                npc->velocity.y *= 1.2f;
        }
    } else if (flag12 && !npc->wet) {
        int32_t num29 = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
        int32_t num30 = tr_f32_to_i32((npc->position.y + (float)npc->height - 16.0f)
                                      / 16.0f);
        int32_t num31 = 0;
        int32_t a;
        int32_t b;
        for (a = -1; a <= 1; a++) {
            for (b = 1; b <= 6; b++) {
                if (tile_liquid(w, num29 + a, num30 + b) > 0
                    || nactive_solid(sim, num29 + a, num30 + b))
                    num31++;
            }
        }
        if (num31 <= 2) {
            if (npc->velocity.x != 0.0f)
                npc->net_update = 1;
            npc->velocity.x *= 0.2f;
            npc->ai[0] = 0.0f;
            npc->ai[1] = (float)(50 + tr_rng_next_max(&sim->main_rand, 50, 40919u));
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 40.0f;
        }
    }
    return TR_TICK_OK;
}

/* ai[0] == 3, 4, 5, 8, 9, 16, 17, 20-23. NPC.cs 40945-40974. */
static int state_pause(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const ai7_ctx_t *c)
{
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    if (npc->ai[0] == 8.0f && npc->ai[1] < 60.0f && c->flag13) {
        npc->ai[1] = 180.0f;
        npc->net_update = 1;
    }
    if (npc->ai[0] == 5.0f) {
        /* Main.sittingManager.AddNPC NPC.cs 40964 (player sitting reads it). */
        int32_t x;
        int32_t y;
        sit_point(npc, &x, &y);
        if (!tile_in(&sim->ck->world, x, y))
            return fail_line(sim, "sit tile out of world", 40954);
        if (!tr_tile_sets_can_be_sat_on_for_npcs(
                (int32_t)tile_type_at(&sim->ck->world, x, y)))
            npc->ai[1] = 0.0f;
        else
            tr_sitting_add_npc(sim, x, y);
    }
    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = (float)(60 + tr_rng_next_max(&sim->main_rand, 60, 40969u));
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(30 + tr_rng_next_max(&sim->main_rand, 60, 40971u));
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

/* ai[0] == 6, 7, 18, 19: facing a player. NPC.cs 40975-40998. */
static int state_face_player(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num34;
    const tr_tick_player_t *pl = NULL;
    if (npc->ai[0] == 18.0f && (npc->local_ai[3] < 1.0f || npc->local_ai[3] > 2.0f))
        npc->local_ai[3] = 2.0f;
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    num34 = (int32_t)npc->ai[2];
    if (num34 >= 0 && num34 < player_limit(sim))
        pl = &sim->players[num34];
    if (num34 < 0 || num34 > 255)
        npc->ai[1] = 0.0f;
    else if (!pl)
        return fail_line(sim, "talk player slot", 40981);
    else if (!player_can_talk(pl)
             || vec_dist(pl->position.x + (float)(pl->width / 2),
                         pl->position.y + (float)(pl->height / 2),
                         npc_center_x(npc), npc_center_y(npc)) > 200.0f
             || !can_hit_line(sim, npc_center_x(npc), npc->position.y,
                              pl->position.x + (float)(pl->width / 2), pl->position.y))
        npc->ai[1] = 0.0f;
    if (npc->ai[1] > 0.0f) {
        int32_t num35 = (npc_center_x(npc) < pl->position.x + (float)(pl->width / 2))
            ? 1 : -1;
        if (num35 != npc->direction)
            npc->net_update = 1;
        npc->direction = num35;
    } else {
        npc->ai[0] = 0.0f;
        npc->ai[1] = (float)(60 + tr_rng_next_max(&sim->main_rand, 60, 40994u));
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(30 + tr_rng_next_max(&sim->main_rand, 60, 40996u));
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_style7_supported_type(int32_t type)
{
    if (type == 37)
        return 1;
    /* Town slimes (King Slime first kill spawns 670). Critters lane. */
    if (type >= 0 && tr_npc_sets_is_town_slime(type))
        return 1;
    /* Town pets: cat, dog, bunny (NPCID.Sets.IsTownPet). */
    if (type == 637 || type == 638 || type == 656)
        return 1;
    return type >= 0 && tr_npc_sets_town_critter(type);
}

int tr_npc_ai_style_007(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    ai7_ctx_t c;
    int flag14 = 0;
    int rc;
    int32_t type;
    int32_t num = 300;
    int32_t num11 = 0;
    int32_t num12 = -1;
    int32_t num13 = -1;
    int32_t j;
    int32_t pn;
    float num2 = 1.0f;
    float num8;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 has no checkpoint");
    memset(&c, 0, sizeof c);
    type = npc->type;
    if (type != 37 && type != 22 && !tr_npc_town_attack_supported_type(type)
        && !(type >= 0 && tr_npc_sets_town_critter(type))
        && !(type >= 0 && tr_npc_sets_is_town_slime(type))
        && type != 637 && type != 638 && type != 656)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 type=%d NPC.cs 39955", (int)type);
    if (type == 638 || type == 656 || tr_npc_sets_is_town_slime(type))
        num = 0;

    c.flag = sim->world.raining ? 1 : 0;
    if (!sim->world.day_time)
        c.flag = 1;
    if (sim->world.eclipse)
        c.flag = 1;
    if (sim->world.slime_rain)
        c.flag = 1;

    /* NPC.cs 39957. IsShimmerVariant: townNpcVariationIndex==1 && set. */
    if (type >= 0 && type < 688)
        sim->world.npc_shimmered_town_npcs[type] =
            (npc->town_npc_variation_index == 1
             && tr_npc_sets_shimmer_town_transform(type)) ? 1u : 0u;
    if (type == 441) {
        /* NPC.cs 39958-39959: the Tax Collector named Andrew gets 200
         * defense (critters lane). */
        int32_t g = npc->given_name;
        if (g >= 0 && g < sim->str_n && sim->str_len[g] == 6
            && memcmp(sim->str_buf + sim->str_off[g], "Andrew", 6) == 0)
            npc->def_defense = 200;
    }

    apply_defense(sim, npc, &num2);

    if (type == 142 && sim->world.net_mode != 1 && !sim->world.x_mas) {
        /* Santa outside Christmas: StrikeNPCNoInteraction(9999), and the AI
         * runs on. NPC.cs 40064-40068. */
        int src = tr_npc_strike_no_interaction_kill(sim, npc);
        if (src != TR_TICK_OK)
            return src;
    }
    if ((type == 148 || type == 149) && npc->local_ai[0] == 0.0f)
        npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand, 1, 5, 40071u);
    if (type == 124) {
        /* NPC.cs 40073-40083. Main.projectile has 1000 slots. */
        int32_t num3 = npc->who_am_i >= 0 && npc->who_am_i < 200
            ? sim->world.npc_lazy_npc_owned_projectile_search_array[npc->who_am_i] : -1;
        int flag2 = 0;
        if (num3 >= 0 && num3 < 1000) {
            const tr_tick_projectile_t *p;
            if (num3 >= TR_TICK_SIM_PROJECTILE_CAP)
                return fail_line(sim, "Mechanic projectile slot", 40076);
            p = &sim->projectiles[num3];
            if (p->active && p->type == 582 && p->ai[1] == (float)npc->who_am_i)
                flag2 = 1;
        }
        npc->local_ai[0] = flag2 ? 1.0f : 0.0f;
    }
    if ((type == 362 || type == 364 || type == 602 || type == 608)
        && sim->world.net_mode != 1
        && (npc->velocity.y > 4.0f || npc->velocity.y < -4.0f || npc->wet)) {
        /* Ducks and birds take to water or air. NPC.cs 40085-40092. */
        int32_t num4 = npc->direction;
        int trc = tr_npc_transform(sim, npc, type + 1);

        if (trc != TR_TICK_OK)
            return trc;
        trc = tr_npc_target_closest(sim, npc, 1);
        if (trc != TR_TICK_OK)
            return trc;
        npc->direction = num4;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    /* NPC.cs 40094-40118. */
    switch (type) {
    case 588: sim->world.npc_saved_golfer = 1; break;
    case 441: sim->world.npc_saved_tax_collector = 1; break;
    case 107: sim->world.npc_saved_goblin = 1; break;
    case 108: sim->world.npc_saved_wizard = 1; break;
    case 124: sim->world.npc_saved_mech = 1; break;
    case 353: sim->world.npc_saved_stylist = 1; break;
    case 369: sim->world.npc_saved_angler = 1; break;
    case 550: sim->world.npc_saved_bartender = 1; break;
    default: break;
    }

    npc->dont_take_damage = 0;
    if (npc->ai[0] == 25.0f)
        return shimmer_state(sim, npc);

    if (type >= 0 && tr_npc_sets_town_critter(type) && npc->target == 255) {
        /* NPC.cs 40198-40211. */
        const tr_tick_player_t *tp;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        if (npc->target < 0 || npc->target >= player_limit(sim))
            return fail_line(sim, "critter target slot", 40200);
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
            update_home(npc, npc->homeless,
                        tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                        npc->home_tile_y);
    } else if (npc->home_tile_x == -1 && npc->home_tile_y == -1
               && npc->velocity.y == 0.0f && !npc->shimmering) {
        /* NPC.cs 40213-40215. (int)Center.X / 16. */
        int32_t hx = tr_f32_to_i32(npc_center_x(npc)) / 16;
        int32_t hy = tr_f32_to_i32(npc->position.y + (float)npc->height + 4.0f) / 16;
        update_home(npc, npc->homeless, hx, hy);
    }

    c.num6 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    c.num7 = tr_f32_to_i32(npc->position.y + (float)npc->height + 1.0f) / 16;
    rc = find_resting_spot(sim, npc, c.num6, c.num7, &c.floor_x, &c.floor_y);
    if (rc != TR_TICK_OK) return rc;
    /* NPC.cs 40221-40222 (critters lane). */
    if (type == 441)
        sim->world.npc_tax_collector = 1;

    npc->direction_y = -1;
    if (npc->direction == 0)
        npc->direction = 1;

    if (npc->ai[0] != 24.0f) {
        pn = player_limit(sim);
        for (j = 0; j < pn; j++) {
            tr_tick_player_t *pl = &sim->players[j];
            if (!pl->active) continue;
            if (player_talk_npc(sim, j) != npc->who_am_i) continue;
            c.flag3 = 1;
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

    if (npc->ai[3] == 1.0f) {
        /* NPC.cs 40246-40255: life = -1, HitEffect(), gone. PlaySound is
         * presentation. */
        npc->life = -1;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    if (type == 37 && sim->world.net_mode != 1) {
        update_home(npc, 0, sim->world.dungeon_x, sim->world.dungeon_y);
        if (sim->world.npc_downed_boss3) {
            /* NPC.cs 40259-40262: the Old Man leaves next tick. */
            npc->ai[3] = 1.0f;
            npc->net_update = 1;
        }
    }
    if (type == 368) {
        /* NPC.cs 40265-40277. */
        npc->homeless = 1;
        if (!sim->world.day_time) {
            if (!npc->shimmering)
                update_home(npc, npc->homeless,
                            tr_f32_to_i32(npc_center_x(npc) / 16.0f),
                            tr_f32_to_i32(npc->position.y + (float)npc->height + 2.0f) / 16);
            if (!c.flag3 && npc->ai[0] == 0.0f) {
                npc->ai[0] = 1.0f;
                npc->ai[1] = 200.0f;
            }
            c.flag = 0;
        }
    }
    if (type == 369 && npc->homeless && npc->wet) {
        /* NPC.cs 40279-40290. */
        float tx = npc_center_x(npc) / 16.0f;
        if (tx < 380.0f || tx > (float)(sim->world.max_tiles_x - 380)) {
            update_home(npc, npc->homeless, sim->world.spawn_tile_x,
                        sim->world.spawn_tile_y);
            npc->ai[0] = 1.0f;
            npc->ai[1] = 200.0f;
        }
        if (npc->position.x / 16.0f < 300.0f)
            npc->direction = 1;
        else if (npc->position.x / 16.0f > (float)(sim->world.max_tiles_x - 300))
            npc->direction = -1;
    }

    if (!in_world(sim, c.num6, c.num7, 0))
        return TR_TICK_OK;
    if (sim->world.net_mode == 1)
        return fail_line(sim, "client section load", 40296);

    {
        uint16_t tt = tile_type_at(&sim->ck->world, c.num6, c.num7);
        int dungeon = (tt < 699 && sim->world.tile_dungeon[tt]) ? 1 : 0;
        if (!npc->homeless && sim->world.net_mode != 1 && npc->town_npc
            && (c.flag || (type == 37 && dungeon))
            && !in_good_rest(sim, npc, c.num6, c.num7, c.floor_x, c.floor_y)) {
            /* NPC.cs 40300-40318: teleport home only when no player is
             * within a screen plus safe range of the NPC or of its floor. */
            int flag4 = 1;
            int k;
            int32_t sw = sim->world.npc_s_width;
            int32_t sh = sim->world.npc_s_height;
            int32_t srx = sim->world.npc_safe_range_x;
            int32_t sry = sim->world.npc_safe_range_y;
            for (k = 0; k < 2 && flag4; k++) {
                int32_t rx;
                int32_t ry;
                int32_t rw = sw + srx * 2;
                int32_t rh = sh + sry * 2;
                int32_t l;
                int32_t pn2 = player_limit(sim);
                if (k == 0) {
                    rx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)
                                       - (float)(sw / 2) - (float)srx);
                    ry = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)
                                       - (float)(sh / 2) - (float)sry);
                } else {
                    rx = c.floor_x * 16 + 8 - sw / 2 - srx;
                    ry = c.floor_y * 16 + 8 - sh / 2 - sry;
                }
                for (l = 0; l < pn2; l++) {
                    const tr_tick_player_t *pl = &sim->players[l];
                    int32_t px;
                    int32_t py;
                    if (!pl->active)
                        continue;
                    px = tr_f32_to_i32(pl->position.x);
                    py = tr_f32_to_i32(pl->position.y);
                    if (rx < px + pl->width && px < rx + rw
                        && ry < py + pl->height && py < ry + rh) {
                        flag4 = 0;
                        break;
                    }
                }
            }
            if (flag4) {
                rc = teleport_to_home(sim, npc, c.floor_x, c.floor_y);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }

    c.flag5 = (type == 300 || type == 447 || type == 610);
    c.flag6 = (type == 616 || type == 617 || type == 625);
    c.flag7 = (type == 361 || type == 445 || type == 687);
    c.flag8 = tr_npc_sets_is_town_slime(type);
    c.flag9 = c.flag6 || c.flag7;
    num8 = 200.0f;
    if (tr_npc_sets_danger_detect_range(type) != -1)
        num8 = (float)tr_npc_sets_danger_detect_range(type);

    if (!c.flag6 && sim->world.net_mode != 1 && !c.flag3) {
        rc = tr_npc_ai_007_search_hostiles(sim, npc, num8, c.floor_x, &c.flag13, &flag14,
                                           &num11, &num12, &num13);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->ai[0] == 0.0f) {
        rc = state_idle(sim, npc, &c);
    } else if (npc->ai[0] == 1.0f) {
        rc = state_walk(sim, npc, &c);
    } else if (npc->ai[0] == 2.0f || npc->ai[0] == 11.0f) {
        /* NPC.cs 40926-40943. */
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
            npc->ai[1] = (float)(60 + tr_rng_next_max(&sim->main_rand, 60, 40941u));
            npc->net_update = 1;
        }
        rc = TR_TICK_OK;
    } else if (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f || npc->ai[0] == 5.0f
               || npc->ai[0] == 8.0f || npc->ai[0] == 9.0f || npc->ai[0] == 16.0f
               || npc->ai[0] == 17.0f || npc->ai[0] == 20.0f || npc->ai[0] == 21.0f
               || npc->ai[0] == 22.0f || npc->ai[0] == 23.0f) {
        rc = state_pause(sim, npc, &c);
    } else if (npc->ai[0] == 6.0f || npc->ai[0] == 7.0f || npc->ai[0] == 18.0f
               || npc->ai[0] == 19.0f) {
        rc = state_face_player(sim, npc);
    } else if (npc->ai[0] == 10.0f || npc->ai[0] == 12.0f || npc->ai[0] == 13.0f
               || npc->ai[0] == 14.0f || npc->ai[0] == 15.0f) {
        rc = tr_npc_ai_007_attack_state(sim, npc, num2, c.flag13, num11, num12, num13);
    } else if (npc->ai[0] == 24.0f) {
        /* NPC.cs 41784-41798. */
        float ar, ag, ab;
        npc->velocity.x *= 0.8f;
        npc->ai[1] -= 1.0f;
        npc->local_ai[3] += 1.0f;
        npc->direction = 1;
        npc->sprite_direction = 1;
        magic_aura_rgb(npc, &ar, &ag, &ab);
        rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, ar, ag, ab); /* NPC.cs 41791 */
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->ai[1] <= 0.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 480.0f;
            npc->ai[2] = 0.0f;
            npc->local_ai[1] = 480.0f;
            npc->net_update = 1;
        }
        rc = TR_TICK_OK;
    } else {
        rc = tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                              "unimplemented AI_007 ai[0]=%g NPC.cs 40565",
                              (double)npc->ai[0]);
    }
    if (rc != TR_TICK_OK) return rc;

    if (c.flag8 && npc->wet) {
        /* Town slime swims up. NPC.cs 41801-41814 (critters lane). */
        int32_t num84 = tr_f32_to_i32((npc->position.x + (float)npc->width / 2.0f) / 16.0f);
        if (npc->collide_x || (num84 < 5 && npc->direction == -1)
            || (num84 > sim->world.max_tiles_x - 5 && npc->direction == 1)) {
            npc->direction *= -1;
            npc->velocity.x *= -0.25f;
            npc->net_update = 1;
        }
        npc->velocity.y *= 0.9f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -15.0f)
            npc->velocity.y = -15.0f;
    }
    if ((c.flag6 || c.flag7) && npc->wet) {
        /* Town frogs and goldfish float to the water line. NPC.cs 41816-41845. */
        const tr_world_t *w = &sim->ck->world;
        float cx = npc->position.x + (float)(npc->width / 2);
        float cy = npc->position.y + (float)(npc->height / 2);
        int32_t num86 = tr_f32_to_i32(cx / 16.0f);
        int32_t wx = num86, wy = tr_f32_to_i32(cy / 16.0f);
        float line = 0.0f;
        int has_line = 0;

        if (c.flag7)
            npc->ai[1] = 50.0f;
        if (npc->collide_x || (num86 < 5 && npc->direction == -1)
            || (num86 > sim->world.max_tiles_x - 5 && npc->direction == 1)) {
            npc->direction *= -1;
            npc->velocity.x *= -0.25f;
            npc->net_update = 1;
        }
        /* Collision.GetWaterLine Collision.cs 1076-1113. */
        if (tile_liquid(w, wx, wy - 2) == 0) {
            int32_t k;
            for (k = -1; k <= 1 && !has_line; k++) {
                uint8_t l = tile_liquid(w, wx, wy + k);
                if (l > 0) {
                    line = (float)((wy + k + 1) * 16);
                    line -= (float)((int32_t)l / 16);
                    has_line = 1;
                }
            }
        }
        if (has_line) {
            float num88 = cy + 1.0f;
            if (cy > line) {
                npc->velocity.y -= 0.8f;
                if (npc->velocity.y < -4.0f)
                    npc->velocity.y = -4.0f;
                if (num88 + npc->velocity.y < line)
                    npc->velocity.y = line - num88;
            } else {
                float lim = line - num88;
                npc->velocity.y = npc->velocity.y < lim ? npc->velocity.y : lim;
            }
        } else {
            npc->velocity.y -= 0.2f;
        }
    }

    rc = tr_npc_ai_007_social_attack(sim, npc, c.flag3, c.flag13, flag14, num,
                                     num11, num12, num13);
    if (rc != TR_TICK_OK) return rc;
    if (npc->type == 681) {
        /* TorchID.TorchColor(23) * 0.35. NPC.cs 42153-42162. */
        float tr, tg, tb;
        tr_light_torch_color(sim, 23, &tr, &tg, &tb);
        tr *= 0.35f;
        tg *= 0.35f;
        tb *= 0.35f;
        rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, tr, tg, tb);
        if (rc != TR_TICK_OK) return rc;
    }
    if (npc->type == 683 || npc->type == 687) {
        /* Utils.WrappedLerp(0.75, 1, timeForVisualEffects % 120 / 120).
         * NPC.cs 42165-42167. */
        float pct = fmodf((float)sim->world.time_for_visual_effects, 120.0f) / 120.0f;
        float w = pct * 2.0f, num129;
        if (w > 1.0f)
            w = 2.0f - w;
        num129 = 0.75f + (1.0f - 0.75f) * w;
        rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, 0.25f * num129, 0.25f * num129, 0.1f * num129);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}
