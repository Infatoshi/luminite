/* Exact port of NPC.AI_107_ImprovedWalkers for Etherian Goblin types
 * 552/553/554. Other census style-107 types are registered and fail-closed
 * on unreached branches. Oracle: NPC.cs 31989-31990 / 47347-48585. */

#include "terraria/rotate.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/player/player.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

enum {
    TR_NPC_TARGET_NONE = 0,
    TR_NPC_TARGET_NPC = 1,
    TR_NPC_TARGET_PLAYER = 2
};

static const int32_t k_style107_types[] = {
    552, 553, 554, 555, 556, 557, 561, 562, 563, 566, 567, 568, 569, 570,
    571, 572, 573, 576, 577, 620
};

int tr_npc_style107_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style107_types) / sizeof(k_style107_types[0]); i++) {
        if (k_style107_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int32_t attack_damage_for_projectiles(const tr_tick_sim_t *sim, float normal,
                                             float expert)
{
    /* NPC.GetAttackDamage_ForProjectiles. NPC.cs 1188-1195. */
    float amount = expert_mode(sim) ? 1.0f : 0.0f;

    return tr_f32_to_i32(normal + (expert - normal) * amount);
}

static void safe_normalize(float x, float y, float defx, float defy, float *ox, float *oy)
{
    /* Utils.SafeNormalize Utils.cs 1046-1052; FNA Vector2.Normalize. */
    float inv;

    if ((x == 0.0f && y == 0.0f) || isnan(x) || isnan(y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    inv = 1.0f / (float)sqrt((double)(x * x + y * y));
    *ox = x * inv;
    *oy = y * inv;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_107_ImprovedWalkers NPC.cs %d", line);
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_bottom_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)npc->height;
}

static float pl_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float pl_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float vec_len(float dx, float dy)
{
    /* Vector2.Length / Distance. */
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static float clamp_f32(float v, float lo, float hi)
{
    /* Microsoft.Xna.Framework.MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int sign_f32(float v)
{
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    return s == 1 || s == 2;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

typedef struct {
    int32_t kind;
    float pos_x;
    float pos_y;
    int32_t width;
    int32_t height;
    int32_t hit_x;
    int32_t hit_y;
    int32_t hit_w;
    int32_t hit_h;
} aimed_t;

static int has_player_target(const tr_tick_npc_t *npc)
{
    return npc->target >= 0 && npc->target < 255;
}

static int has_npc_target(const tr_tick_npc_t *npc)
{
    return npc->target >= 300 && npc->target < 500;
}

static int32_t translated_target(const tr_tick_npc_t *npc)
{
    if (has_npc_target(npc))
        return npc->target - 300;
    return npc->target;
}

static int has_valid_target(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    const tr_tick_player_t *pl;
    int32_t ti;
    /* NPC.HasValidTarget. NPC.cs 795-805. */
    if (has_player_target(npc)) {
        ti = npc->target;
        if (ti >= 0 && ti < TR_TICK_SIM_PLAYER_CAP) {
            pl = &sim->players[ti];
            if (pl->active && !pl->dead && !pl->ghost)
                return 1;
        }
    }
    if (tr_npc_sets_uses_new_targetting(npc->type) && has_npc_target(npc)) {
        ti = translated_target(npc);
        if (ti >= 0 && ti < TR_TICK_SIM_NPC_CAP && ti < sim->npc_count)
            return sim->npcs[ti].active ? 1 : 0;
    }
    return 0;
}

static void aimed_clear(aimed_t *t)
{
    memset(t, 0, sizeof(*t));
    t->kind = TR_NPC_TARGET_NONE;
}

static void aimed_from_player(aimed_t *t, const tr_tick_player_t *pl)
{
    t->kind = TR_NPC_TARGET_PLAYER;
    t->pos_x = pl->position.x;
    t->pos_y = pl->position.y;
    t->width = pl->width;
    t->height = pl->height;
    t->hit_x = tr_f32_to_i32(pl->position.x);
    t->hit_y = tr_f32_to_i32(pl->position.y);
    t->hit_w = pl->width;
    t->hit_h = pl->height;
}

static void aimed_from_npc(aimed_t *t, const tr_tick_npc_t *other)
{
    t->kind = TR_NPC_TARGET_NPC;
    t->pos_x = other->position.x;
    t->pos_y = other->position.y;
    t->width = other->width;
    t->height = other->height;
    t->hit_x = tr_f32_to_i32(other->position.x);
    t->hit_y = tr_f32_to_i32(other->position.y);
    t->hit_w = other->width;
    t->hit_h = other->height;
}

/* NPCAimedTarget.Center = Position + Size / 2f. NPCAimedTarget.cs 17. */
static float aimed_center_x(const aimed_t *t)
{
    return t->pos_x + (float)t->width / 2.0f;
}

static float aimed_center_y(const aimed_t *t)
{
    return t->pos_y + (float)t->height / 2.0f;
}

static int get_target_data(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, aimed_t *out)
{
    /* NPC.GetTargetData. NPC.cs 983-992. */
    aimed_clear(out);
    if (!has_valid_target(sim, npc))
        return TR_TICK_OK;
    if (tr_npc_sets_uses_new_targetting(npc->type) && has_npc_target(npc)) {
        int32_t ti = translated_target(npc);
        if (ti < 0 || ti >= TR_TICK_SIM_NPC_CAP || ti >= sim->npc_count)
            return fail_line(sim, 989);
        aimed_from_npc(out, &sim->npcs[ti]);
        return TR_TICK_OK;
    }
    {
        int32_t ti = npc->target;
        const tr_tick_player_t *pl;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = player_at(sim, ti);
        if (!pl)
            return fail_line(sim, 991);
        /* GetTargetData default ignorePlayerTankPets=true. NPC.cs 983. */
        aimed_from_player(out, pl);
    }
    return TR_TICK_OK;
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

static int can_hit_rect(tr_tick_sim_t *sim, float x1, float y1, int32_t w1, int32_t h1,
                        float x2, float y2, int32_t w2, int32_t h2)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit(&cq, x1, y1, w1, h1, x2, y2, w2, h2);
}

static int can_hit_line_rect(tr_tick_sim_t *sim, float x1, float y1, int32_t w1, int32_t h1,
                             float x2, float y2, int32_t w2, int32_t h2)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, x1, y1, w1, h1, x2, y2, w2, h2);
}

static int should_face_player(const tr_tick_npc_t *npc, const tr_tick_player_t *pl,
                              float tank_dist)
{
    /* NPC.ShouldFaceTarget Player case. NPC.cs 58894-58911. */
    float num;
    if (pl->dead)
        return 0;
    if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
        && npc->direction != 0)
        return 0;
    num = (float)(pl->width + pl->height + npc->width + npc->height) / 4.0f + 800.0f;
    if (pl->item_animation == 0 && pl->aggro < 0 && tank_dist > num) {
        if (npc->old_target >= 0)
            return npc->old_target >= 255;
        return 1;
    }
    return 1;
}

static int target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face);

int tr_npc_target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face)
{
    return target_closest_old_ones(sim, npc, face);
}

static int targeting_method(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face)
{
    /* nPCTargetingMethod: TargetClosestOldOnesInvasion for the Old One's
     * Army, else NPCUtils.TargetClosestCommon (TargetClosest). NPC.cs
     * 47415-47417, NPCUtils.cs 257-260. */
    if (tr_npc_sets_belongs_to_invasion_old_ones_army(npc->type))
        return target_closest_old_ones(sim, npc, face);
    return tr_npc_target_closest(sim, npc, face);
}

static int target_closest_old_ones(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int face)
{
    /* NPCUtils.TargetClosestOldOnesInvasion. NPCUtils.cs 224-232. */
    float npc_best = 3.402823466e+38f;
    int32_t npc_idx = -1;
    float tank_adj = 3.402823466e+38f;
    float tank_real = 3.402823466e+38f;
    int32_t tank_idx = -1;
    int32_t i;
    int32_t n;
    float sx = npc_center_x(npc);
    float sy = npc_center_y(npc);
    int found_npc;
    int found_tank;
    int use_npc;

    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        float dx;
        float dy;
        float d2;
        if (!other->active || other->who_am_i == npc->who_am_i)
            continue;
        /* SearchFilters.OnlyCrystal. NPCUtils.cs 14-18. */
        if (other->type != 548 || other->dont_take_damage_from_hostiles)
            continue;
        dx = sx - npc_center_x(other);
        dy = sy - npc_center_y(other);
        d2 = dx * dx + dy * dy;
        if (d2 < npc_best) {
            npc_idx = i;
            npc_best = d2;
        }
    }

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *pl = &sim->players[i];
        float dx;
        float dy;
        float dist;
        float adj;
        int no_aggro;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        dx = sx - pl_center_x(pl);
        dy = sy - pl_center_y(pl);
        dist = vec_len(dx, dy);
        /* OnlyPlayersInCertainDistance(searcher.Center, 200f). */
        if (dist > 200.0f)
            continue;
        adj = dist - (float)pl->aggro;
        no_aggro = (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]) ? 1 : 0;
        if (no_aggro && npc->direction == 0)
            adj += 1000.0f;
        if (adj < tank_adj) {
            tank_idx = i;
            tank_adj = adj;
            tank_real = dist;
        }
        if (pl->tank_pet >= 0 && !no_aggro)
            return fail_line(sim, 207);
    }
    (void)tank_real;

    found_npc = npc_idx != -1;
    found_tank = tank_idx != -1;
    if (found_npc && found_tank)
        use_npc = ((float)sqrt((double)npc_best) < tank_adj) ? 1 : 0;
    else if (found_npc)
        use_npc = 1;
    else if (found_tank)
        use_npc = 0;
    else
        return TR_TICK_OK;

    if (use_npc) {
        tr_tick_npc_t *other = &sim->npcs[npc_idx];
        npc->target = other->who_am_i + 300;
        npc->target_rect.x = tr_f32_to_i32(other->position.x);
        npc->target_rect.y = tr_f32_to_i32(other->position.y);
        npc->target_rect.w = other->width;
        npc->target_rect.h = other->height;
        if (face) {
            /* NPC.FaceTarget. NPC.cs 58918-58921. */
            npc->direction = (!((float)(npc->target_rect.x + npc->target_rect.w / 2)
                                < npc_center_x(npc))) ? 1 : -1;
            npc->direction_y = (!((float)(npc->target_rect.y + npc->target_rect.h / 2)
                                  < npc_center_y(npc))) ? 1 : -1;
        }
        return TR_TICK_OK;
    }

    {
        const tr_tick_player_t *pl = player_at(sim, tank_idx);
        int face_ok;
        if (!pl)
            return fail_line(sim, 228);
        npc->target = tank_idx;
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
        face_ok = should_face_player(npc, pl, tank_real);
        if (face_ok && face) {
            /* NPC.FaceTarget. NPC.cs 58918-58921. */
            npc->direction = (!((float)(npc->target_rect.x + npc->target_rect.w / 2)
                                < npc_center_x(npc))) ? 1 : -1;
            npc->direction_y = (!((float)(npc->target_rect.y + npc->target_rect.h / 2)
                                  < npc_center_y(npc))) ? 1 : -1;
        }
    }
    return TR_TICK_OK;
}

static int step_up_grav1(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Collision.StepUp gravDir=1, holdsMatching=false, specialChecksMode=0.
     * Collision.cs 2588-2684. */
    const tr_world_t *w = &sim->ck->world;
    int32_t num = 0;
    float vx = npc->velocity.x;
    float px;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    int flag = 1;
    int flag2 = 1;
    int flag3 = 1;
    int flag4 = 1;
    int sol;
    int sol_top;
    int sol2;
    int sol_top2;
    int32_t max_x = sim->world.max_tiles_x;
    int32_t max_y = sim->world.max_tiles_y;

    if (vx < 0.0f)
        num = -1;
    if (vx > 0.0f)
        num = 1;
    px = npc->position.x + vx;
    num2 = tr_f32_to_i32((px + (float)(npc->width / 2)
                          + (float)((npc->width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f32_to_i32((npc->position.y + (float)npc->height - 1.0f) / 16.0f);
    num4 = npc->height / 16 + ((npc->height % 16 != 0) ? 1 : 0);
    if (!tr_worldgen_in_world(num2, num3, 0, max_x, max_y) || !tile_in(w, num2, num3))
        return TR_TICK_OK;
    for (i = 1; i < num4 + 2; i++) {
        int32_t ty = num3 - i;
        if (!tr_worldgen_in_world(num2, ty, 0, max_x, max_y) || !tile_in(w, num2, ty))
            return TR_TICK_OK;
    }
    if (!tr_worldgen_in_world(num2 - num, num3 - num4, 0, max_x, max_y)
        || !tile_in(w, num2 - num, num3 - num4))
        return TR_TICK_OK;
    for (j = 2; j < num4 + 1; j++) {
        int32_t ty = num3 - j;
        int tsolid;
        int ttop;
        if (!tr_worldgen_in_world(num2, ty, 0, max_x, max_y) || !tile_in(w, num2, ty))
            return TR_TICK_OK;
        tsolid = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, ty));
        ttop = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2, ty));
        if (tsolid < 0 || ttop < 0)
            return fail_line(sim, 2624);
        flag = flag && (!tile_nactive(w, num2, ty) || !tsolid || ttop);
    }
    {
        int tsolid = main_tile_solid(sim, (int32_t)tile_type_at(w, num2 - num, num3 - num4));
        int ttop = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2 - num, num3 - num4));
        if (tsolid < 0 || ttop < 0)
            return fail_line(sim, 2628);
        flag2 = flag2 && (!tile_nactive(w, num2 - num, num3 - num4) || !tsolid || ttop);
    }
    if (!tile_in(w, num2, num3 - 1) || !tile_in(w, num2, num3 - (num4 + 1)))
        return TR_TICK_OK;
    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, num3 - 1));
    sol_top = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2, num3 - 1));
    sol2 = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, num3 - (num4 + 1)));
    sol_top2 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2, num3 - (num4 + 1)));
    if (sol < 0 || sol_top < 0 || sol2 < 0 || sol_top2 < 0)
        return fail_line(sim, 2637);
    flag3 = flag3 && (!tile_nactive(w, num2, num3 - 1) || !sol || sol_top
                      || (tile_slope(w, num2, num3 - 1) == 1
                          && npc_center_x(npc) > (float)(num2 * 16))
                      || (tile_slope(w, num2, num3 - 1) == 2
                          && npc_center_x(npc) < (float)(num2 * 16 + 16))
                      || (tile_half(w, num2, num3 - 1)
                          && (!tile_nactive(w, num2, num3 - (num4 + 1))
                              || !sol2 || sol_top2)));
    {
        int tsolid = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, num3));
        int ttop = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2, num3));
        int tsolid1 = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, num3 - 1));
        int ttop1 = main_tile_solid_top(sim, (int32_t)tile_type_at(w, num2, num3 - 1));
        int slope0;
        if (tsolid < 0 || ttop < 0 || tsolid1 < 0 || ttop1 < 0)
            return fail_line(sim, 2640);
        slope0 = tile_slope(w, num2, num3);
        flag4 = flag4 && ((tile_nactive(w, num2, num3)
                           && (!tile_top_slope(w, num2, num3)
                               || (slope0 == 1 && npc_center_x(npc) < (float)(num2 * 16))
                               || (slope0 == 2 && npc_center_x(npc) > (float)(num2 * 16 + 16)))
                           && (!tile_top_slope(w, num2, num3)
                               || npc->position.y + (float)npc->height > (float)(num3 * 16))
                           && (tsolid && !ttop))
                          || (tile_half(w, num2, num3 - 1)
                              && tile_nactive(w, num2, num3 - 1)));
        flag4 = flag4 && (!ttop || !ttop1);
    }
    if (!((float)(num2 * 16) < px + (float)npc->width)
        || !((float)(num2 * 16 + 16) > px))
        return TR_TICK_OK;
    if (!(flag4 && flag3 && flag && flag2))
        return TR_TICK_OK;
    {
        float num5 = (float)(num3 * 16);
        float num6;
        if (tile_half(w, num2, num3 - 1))
            num5 -= 8.0f;
        else if (tile_half(w, num2, num3))
            num5 += 8.0f;
        if (!(num5 < npc->position.y + (float)npc->height))
            return TR_TICK_OK;
        num6 = npc->position.y + (float)npc->height - num5;
        if ((double)num6 <= 16.1) {
            npc->gfx_off_y += npc->position.y + (float)npc->height - num5;
            npc->position.y = num5 - (float)npc->height;
            if (num6 < 9.0f)
                npc->step_speed = 1.0f;
            else
                npc->step_speed = 2.0f;
        }
    }
    return TR_TICK_OK;
}

/* VanillaFindFrame 555-557 (bomber) and 561-563 (javelin thrower).
 * NPC.cs 51409-51477. atk_last: last attack frame (16 / 13); atk_reset:
 * ai[1] that restarts the swing (41 / 89); air / idle frames; run_off. */
static int find_frame_ranged(tr_tick_npc_t *npc, int32_t num, int32_t atk_last,
                             float atk_reset, int32_t air, int32_t idle, int32_t run_off)
{
    if (npc->ai[1] > 0.0f && npc->ai[0] > 0.0f) {
        npc->sprite_direction = npc->direction;
        if (npc->frame.y < num * 10 || npc->frame.y > num * atk_last
            || npc->ai[1] == atk_reset) {
            npc->frame.y = num * 10;
            npc->frame_counter = 0.0;
        }
        if ((npc->frame_counter += 1.0) >= 6.0 && npc->frame.y < num * atk_last) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        return TR_TICK_OK;
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * air;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * idle;
        return TR_TICK_OK;
    }
    npc->frame_counter += fabs((double)npc->velocity.x);
    if (npc->frame_counter >= 64.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * ((int32_t)(npc->frame_counter / 8.0) + run_off);
    return TR_TICK_OK;
}

/* VanillaFindFrame 572/573 (Etherian Kobold). NPC.cs 51480-51530.
 * EmoteBubble.NewBubble is presentation state outside the checkpoint. */
static int find_frame_kobold(tr_tick_npc_t *npc, int32_t num)
{
    int32_t air = 16, idle = 0, off = 0;

    if (npc->ai[0] > 0.0f && npc->ai[1] == 0.0f) {
        npc->sprite_direction = npc->direction;
        if (npc->frame.y != num * 8 || npc->frame_counter > 2.0) {
            npc->frame.y = num * 8;
            npc->frame_counter = 0.0;
        }
        if (npc->frame_counter == 0.0)
            npc->frame_counter = 1.0;
        return TR_TICK_OK;
    }
    if (npc->ai[1] == 1.0f) {
        air = 17;
        idle = 8;
        off = 8;
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * air;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * idle;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 64.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * ((int32_t)(npc->frame_counter / 8.0) + off);
    return TR_TICK_OK;
}

/* VanillaFindFrame 568/569 (Withered Beast). NPC.cs 50798-50989. */
static int find_frame_withered(tr_tick_npc_t *npc, int32_t num)
{
    static const int32_t seq[27] = { 8, 9, 10, 7, 8, 9, 10, 7, 8, 9, 10, 7, 8, 9,
                                     10, 7, 8, 9, 10, 7, 8, 9, 10, 11, 12, 13, 14 };

    if (npc->ai[0] > 0.0f) {
        int32_t f = npc->frame.y / num, k;

        npc->sprite_direction = npc->direction;
        if (f < 5 || f > 16)
            npc->frame_counter = 0.0;
        f = 7;
        npc->frame_counter += 1.0;
        for (k = 1; k <= 27; k++)
            if (npc->frame_counter >= (double)(5 * k))
                f = seq[k - 1];
        if (npc->frame_counter >= 270.0) {
            f = 14;
            npc->frame_counter -= 10.0;
        }
        npc->frame.y = num * f;
        return TR_TICK_OK;
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 4;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 6;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 56.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * (int32_t)(npc->frame_counter / 8.0);
    return TR_TICK_OK;
}

/* VanillaFindFrame 570/571 (Drakin). NPC.cs 51371-51403. */
static int find_frame_drakin(tr_tick_npc_t *npc, int32_t num)
{
    if (npc->ai[1] > 0.0f && npc->ai[0] > 0.0f) {
        int32_t n232 = 5;

        npc->sprite_direction = npc->direction;
        if (npc->frame.y < num * 10 || npc->frame.y > num * 15 || npc->ai[1] == 59.0f) {
            npc->frame.y = num * 10;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y == num * 14)
            n232 = 35;
        if ((npc->frame_counter += 1.0) >= (double)n232 && npc->frame.y < num * 15) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        return TR_TICK_OK;
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 9;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 64.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * (int32_t)(npc->frame_counter / 8.0 + 2.0);
    return TR_TICK_OK;
}

/* VanillaFindFrame 566/567 (raised skeletons). NPC.cs 51248-51266. */
static int find_frame_skeleton(tr_tick_npc_t *npc, int32_t num)
{
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 8;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 64.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * (int32_t)(npc->frame_counter / 8.0);
    return TR_TICK_OK;
}

/* VanillaFindFrame 576/577 (Ogre): frame.Y is a row index, Width 80.
 * NPC.cs 51267-51369. */
static int find_frame_ogre(tr_tick_npc_t *npc)
{
    int32_t f = npc->frame.y;

    npc->frame.w = 80;
    if (npc->ai[0] > 0.0f && npc->ai[1] == 0.0f) {
        int32_t d = 4;

        npc->sprite_direction = npc->direction;
        if (f < 11 || f > 20) {
            f = 11;
            npc->frame_counter = 0.0;
        }
        if (f == 13 || f == 19)
            d = 8;
        if (f == 14 || f == 18)
            d = 2;
        if ((npc->frame_counter += 1.0) >= (double)d && f < 20) {
            npc->frame_counter = 0.0;
            f++;
        }
    } else if (npc->ai[0] > 0.0f && npc->ai[1] == 2.0f) {
        int32_t d = 5;
        int adv = 1;

        npc->sprite_direction = npc->direction;
        if (f < 37 || f > 47) {
            f = 39;
            npc->frame_counter = 0.0;
        }
        if (f == 42)
            d = 6;
        if (f == 45)
            d = 8;
        if (f == 46)
            d = 4;
        if (f == 47)
            d = 26;
        if (f == 37 || f == 38)
            d = 7;
        if (f == 46 && npc->velocity.y != 0.0f)
            adv = 0;
        if (f == 38)
            adv = 0;
        if (adv)
            npc->frame_counter += 1.0;
        if (npc->frame_counter >= (double)d) {
            if (f < 47) {
                npc->frame_counter = 0.0;
                f++;
            } else {
                f = 37;
                npc->frame_counter = 0.0;
            }
        }
    } else if (npc->ai[0] > 0.0f && npc->ai[1] == 1.0f) {
        npc->sprite_direction = npc->direction;
        if (f < 21 || f > 38) {
            f = 21;
            npc->frame_counter = 0.0;
        }
        if ((npc->frame_counter += 1.0) >= 5.0 && f < 38) {
            npc->frame_counter = 0.0;
            f++;
        }
    } else {
        if (npc->velocity.y == 0.0f)
            npc->sprite_direction = npc->direction;
        if (npc->velocity.y != 0.0f) {
            npc->frame_counter = 0.0;
            f = 43;
        } else if (npc->velocity.x == 0.0f) {
            npc->frame_counter = 0.0;
            f = 0;
        } else {
            npc->frame_counter += (double)fabsf(npc->velocity.x);
            if (npc->frame_counter >= 60.0 || npc->frame_counter < 0.0)
                npc->frame_counter = 0.0;
            f = 1 + (int32_t)(npc->frame_counter / 6.0);
        }
    }
    npc->frame.y = f;
    return TR_TICK_OK;
}

static int find_frame_goblin(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame types 552/553/554. NPC.cs 51158-51191. */
    if (npc->ai[0] > 0.0f) {
        npc->sprite_direction = npc->direction;
        if (npc->frame.y < num * 10 || npc->frame.y > num * 13 || npc->ai[1] == 29.0f) {
            npc->frame.y = num * 10;
            npc->frame_counter = 0.0;
        }
        if ((npc->frame_counter += 1.0) >= 6.0 && npc->frame.y < num * 13) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        return TR_TICK_OK;
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    if (npc->velocity.y != 0.0f
        || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 8;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 9;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter >= 64.0 || npc->frame_counter < 0.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * tr_f64_to_i32(npc->frame_counter / 8.0);
    return TR_TICK_OK;
}

static int find_frame_620(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame type 620. NPC.cs 51970-52061. */
    if (npc->ai[1] > 0.0f && npc->ai[0] > 0.0f) {
        int32_t num222 = 5;

        npc->sprite_direction = npc->direction;
        if (npc->frame.y < num * 14 || npc->frame.y > num * 20 || npc->ai[1] == 59.0f) {
            npc->frame.y = num * 14;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y == num * 17 || npc->frame.y == num * 16)
            num222 = 3;
        if ((npc->frame_counter += 1.0) >= (double)num222 && npc->frame.y < num * 20) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->ai[1] > 0.0f && npc->frame.y == num * 18)
                npc->frame.y = num * 16;
        }
        return TR_TICK_OK;
    }
    if (npc->wet) {
        float num223;

        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
        if (npc->sprite_direction != npc->direction) {
            npc->rotation *= -1.0f;
            npc->sprite_direction = npc->direction;
        }
        num223 = (float)atan2((double)(npc->velocity.y * (float)npc->direction),
                              (double)(npc->velocity.x * (float)npc->direction));
        if (fabsf(npc->rotation - num223) >= 3.14159274f) {
            if (num223 < npc->rotation)
                npc->rotation -= 6.28318548f;
            else
                npc->rotation += 6.28318548f;
        }
        npc->rotation = (npc->rotation * 4.0f + num223) / 5.0f;
        npc->frame_counter += (double)fabsf((float)sqrt((double)(npc->velocity.x * npc->velocity.x
                                                                 + npc->velocity.y * npc->velocity.y)));
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num > 13)
            npc->frame.y = num * 8;
        else if (npc->frame.y / num < 8)
            npc->frame.y = num * 13;
        return TR_TICK_OK;
    }
    if ((double)npc->rotation > 3.14)
        npc->rotation -= 6.28f;
    if ((double)npc->rotation > -0.01 && (double)npc->rotation < 0.01)
        npc->rotation = 0.0f;
    else
        npc->rotation *= 0.9f;
    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            return TR_TICK_OK;
        }
        if (npc->frame.y < num * 2)
            npc->frame.y = num * 2;
        npc->frame_counter += (double)fabsf(npc->velocity.x);
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 9.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y / num > 7)
            npc->frame.y = num * 2;
    } else {
        npc->frame_counter = 0.0;
        npc->frame.y = num;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style107(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int rc;
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    switch (npc->type) {
    case 552:
    case 553:
    case 554:
        rc = find_frame_goblin(npc, num);
        break;
    case 555:
    case 556:
    case 557:
        rc = find_frame_ranged(npc, num, 16, 41.0f, 1, 0, 2);
        break;
    case 561:
    case 562:
    case 563:
        rc = find_frame_ranged(npc, num, 13, 89.0f, 8, 9, 0);
        break;
    case 572:
    case 573:
        rc = find_frame_kobold(npc, num);
        break;
    case 566:
    case 567:
        rc = find_frame_skeleton(npc, num);
        break;
    case 568:
    case 569:
        rc = find_frame_withered(npc, num);
        break;
    case 570:
    case 571:
        rc = find_frame_drakin(npc, num);
        break;
    case 576:
    case 577:
        rc = find_frame_ogre(npc);
        break;
    case 620:
        rc = find_frame_620(npc, num);
        break;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-107 type NPC.cs 51158");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static float slot_invalid(void)
{
    /* SlotId.Invalid.ToFloat(): bits 0x0000FFFF. SlotId.cs 5, 60. */
    union {
        uint32_t u;
        float f;
    } c;

    c.u = 65535u;
    return c.f;
}

static float nd(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

/* spinningpoint.RotatedByRandom(pi) (Utils.cs 988): two NextDouble. */
static void rot_random(tr_tick_sim_t *sim, float x, float y, float *ox, float *oy,
                       uint32_t site)
{
    /* spinningpoint.RotatedByRandom(pi). Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, x, y, 3.1415927410125732, site);

    *ox = r.x;
    *oy = r.y;
}

/* Kobold / Kobold Glider blast visuals (NPC.cs 47586-47624 and
 * 49743-49780): the NPC is already 192x192 and centred. */
int tr_npc_dd2_kobold_blast_visuals(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    float w = (float)npc->width;
    int32_t k;
    int rc;

#define DNEW(t, a, sc)                                                              \
    do {                                                                            \
        ds = 6000;                                                                  \
        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,     \
                             npc->height, (t), 0.0f, 0.0f, (a), 0, 0, 0, 0, (sc), &ds); \
        if (rc != TR_TICK_OK)                                                       \
            return rc;                                                              \
    } while (0)
    for (k = 0; k < 4; k++) {
        int32_t ds;
        float rx, ry, d;

        DNEW(31, 100, 1.5f);
        rot_random(sim, 0.0f, 1.0f, &rx, &ry, 47590u);
        d = nd(sim, 47590u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx * d * w / 2.0f,
                                  cy + ry * d * w / 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 20; k++) {
        int32_t ds;
        float rx, ry, d;

        DNEW(6, 200, 3.7f);
        rot_random(sim, 0.0f, 1.0f, &rx, &ry, 47595u);
        d = nd(sim, 47595u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx * d * w / 2.0f,
                                  cy + ry * d * w / 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
        DNEW(6, 100, 1.5f);
        rot_random(sim, 0.0f, 1.0f, &rx, &ry, 47599u);
        d = nd(sim, 47599u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + rx * d * w / 4.0f,
                                  cy + ry * d * w / 4.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        /* UnitX.RotatedByRandom(pi).RotatedBy(velocity.ToRotation()). */
        double vr = (double)(float)atan2((double)npc->velocity.y, (double)npc->velocity.x);
        float vc = (float)cos(vr), vs = (float)sin(vr);

        for (k = 0; k < 18; k++) {
            int32_t ds;
            float rx, ry, qx, qy;
            int first = k < 6;

            if (first)
                DNEW(6, 0, 2.7f);
            else
                DNEW(31, 0, 1.5f);
            rot_random(sim, 1.0f, 0.0f, &rx, &ry, 47605u);
            qx = 0.0f + (rx * vc - ry * vs);
            qy = 0.0f + (rx * vs + ry * vc);
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + qx * w / 2.0f,
                                      cy + qy * w / 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
#undef DNEW
    for (k = 0; k < 5; k++) {
        int32_t gs = 600, gt;
        float gx, gy, rx, ry, d, vx, vy;

        gx = npc->position.x
            + (float)(npc->width * tr_rng_next_max(&sim->main_rand, 100, 47619u)) / 100.0f
            - 10.0f;
        gy = npc->position.y
            + (float)(npc->height * tr_rng_next_max(&sim->main_rand, 100, 47619u)) / 100.0f
            - 10.0f;
        gt = tr_rng_next_range(&sim->main_rand, 61, 64, 47619u);
        rc = tr_npc_gore_new_slot(sim, gx, gy, 0.0f, 0.0f, gt, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        rot_random(sim, 0.0f, 1.0f, &rx, &ry, 47620u);
        d = nd(sim, 47620u);
        tr_npc_gore_set_vec2(sim, gs, "position", cx + rx * d * w / 2.0f,
                             cy + ry * d * w / 2.0f);
        tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
        vx *= 0.3f;
        vy *= 0.3f;
        vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 47622u) * 0.05f;
        vy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 47623u) * 0.05f;
        tr_npc_gore_set_vec2(sim, gs, "velocity", vx, vy);
    }
    return TR_TICK_OK;
}

/* Kobold 572/573 detonation (ai[1] == 2). NPC.cs 47580-47632. */
static int kobold_blast(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    int rc;

    npc->position.x = cx;
    npc->position.y = cy;
    npc->width = 192;
    npc->height = 192;
    npc->position.x = cx - (float)(npc->width / 2);
    npc->position.y = cy - (float)(npc->height / 2);
    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    if (expert_mode(sim))
        return fail_line(sim, 47588);
    npc->damage = tr_f32_to_i32(80.0f * tr_npc_enemy_damage_multiplier(sim) * npc->strength_multiplier);
    npc->alpha = 255;
    rc = tr_npc_dd2_kobold_blast_visuals(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->ai[0] += 1.0f;
    if (npc->ai[0] >= 3.0f) {
        npc->life = 0;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_107(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int flag2 = 0;
    int flag5 = 0;
    int flag7 = 1;
    float num7 = 0.9f;
    int flag8 = 0;
    int flag12 = 0;
    int flag17 = 0;
    int flag18 = 1;
    int flag19 = 0;
    int32_t num21 = 30;
    int flag20 = 0;
    int flag21 = 0;
    int flag22 = 0;
    int flag23 = 0;
    int flag24 = 0;
    float num23 = 1.0f;
    float num24 = 0.07f;
    float num25 = 0.8f;
    float num26;
    int flag25;
    int flag26 = 0;
    int32_t num27 = 1;
    int flag27 = 0;
    int flag28 = 0;
    int flag29;
    int flag30 = 1;
    int32_t num22 = 0;
    int32_t num8 = 70, num9 = 35, num11 = 1, num12 = 81, num17 = 1;
    float num10 = 11.0f, num13 = 700.0f, num14 = 0.0f, num15 = 0.1f, num16 = 0.5f;
    float num18 = 1.0f, num19 = 30.0f, num20 = 0.0f, vec_x = 0.0f, vec_y = 0.0f;
    int flag13 = 0, flag14 = 0, flag15 = 1, flag16 = 0, flag3 = 0, flag4 = 0;
    int32_t num = 32, num2 = 15;
    float num3 = 9.0f;
    float num4 = 40.0f;
    int32_t num5 = 30;
    int32_t num6 = 0;
    aimed_t target;
    int rc;
    int32_t type;
    int flag32 = 0;
    const tr_world_t *w;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_107 has no sim");
    type = npc->type;
    if (!tr_npc_style107_supported_type(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=107 NPC.cs 47347",
                                (int)type);
    }

    /* NPC.cs 47349-47414. */
    flag = (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f && !npc->just_hit) ? 1 : 0;
    num26 = (float)(npc->width / 2 + 6);
    flag25 = npc->direction_y < 0;
    rc = get_target_data(sim, npc, &target);
    if (rc != TR_TICK_OK)
        return rc;

    if (tr_npc_sets_belongs_to_invasion_old_ones_army(type)
        && target.kind == TR_NPC_TARGET_NPC) {
        int32_t ti = translated_target(npc);
        if (ti < 0 || ti >= TR_TICK_SIM_NPC_CAP || ti >= sim->npc_count)
            return fail_line(sim, 47419);
        if (sim->npcs[ti].type == 548 && sim->npcs[ti].dont_take_damage_from_hostiles) {
            rc = targeting_method(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = get_target_data(sim, npc, &target);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    flag29 = tr_npc_sets_fighter_uses_dd2_portal_appear_effect(type);
    if (flag29 && target.kind != TR_NPC_TARGET_NONE) {
        int hit = can_hit_rect(sim, npc_center_x(npc), npc_center_y(npc), 0, 0,
                               aimed_center_x(&target), aimed_center_y(&target), 0, 0);
        int dir_ok = (npc->direction == sign_f32(aimed_center_x(&target) - npc_center_x(npc))) ? 1 : 0;
        int fly_alt = 0;
        if (npc->no_gravity) {
            float dist = vec_len(npc_center_x(npc) - aimed_center_x(&target),
                                 npc_center_y(npc) - aimed_center_y(&target));
            fly_alt = (dist > 50.0f && npc_center_y(npc) > aimed_center_y(&target)) ? 1 : 0;
        }
        flag2 = (!hit && (dir_ok || fly_alt)) ? 1 : 0;
        if (!(npc->ai[0] <= 0.0f))
            flag2 = 0;
    }

    if (flag2) {
        if (npc->velocity.y == 0.0f
            || fabsf(aimed_center_y(&target) - npc_center_y(npc)) > 800.0f) {
            npc->no_gravity = 1;
            npc->no_tile_collide = 1;
        }
    } else {
        npc->no_gravity = 0;
        npc->no_tile_collide = 0;
    }

    switch (type) {
    case 552:
    case 553:
    case 554:
        /* NPC.cs 47519-47536. */
        num22 = 1000;
        flag5 = 1;
        flag21 = 1; /* DD2Event.EnemiesShouldChasePlayers always true. DD2Event.cs 62-67. */
        if (type == 553) {
            num24 += 0.01f;
            num23 += 0.2f;
        }
        if (type == 554) {
            num24 += 0.02f;
            num23 += 0.4f;
        }
        if (!(npc->local_ai[3] >= 60.0f))
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        break;
    case 555:
    case 556:
    case 557: {
        /* Etherian Goblin Bomber. NPC.cs 47831-47876. */
        int num33 = npc->local_ai[3] >= 60.0f;

        num22 = 800;
        flag21 = 1;
        flag24 = 1;
        flag12 = 1;
        flag15 = npc->ai[1] > 18.0f;
        num8 = 42;
        num9 = 18;
        num12 = 681;
        num11 = 10;
        vec_y -= 14.0f;
        num15 = 0.4f;
        num16 = 0.5f;
        num13 = 280.0f;
        num10 = 6.0f;
        if (!num33) {
            num13 = 1.0f;
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        }
        if (type == 555) {
            num23 = 0.88f;
            num16 = 0.6f;
            num11 = attack_damage_for_projectiles(sim, 20.0f, 15.0f);
        }
        if (type == 556) {
            num23 = 0.88f;
            num16 = 0.6f;
            num11 = attack_damage_for_projectiles(sim, 30.0f, 25.0f);
        }
        if (type == 557) {
            num23 = 1.12f;
            num16 = 0.4f;
            num11 = attack_damage_for_projectiles(sim, 40.0f, 35.0f);
        }
        break;
    }
    case 561:
    case 562:
    case 563: {
        /* Etherian Javelin Thrower. NPC.cs 47777-47829. */
        int num36 = npc->local_ai[3] >= 60.0f;

        if (npc->ai[1] == 82.0f)
            num22 = 7;
        flag21 = 1;
        flag24 = 1;
        flag12 = 1;
        flag15 = npc->ai[1] > 82.0f;
        num8 = 90;
        num9 = 82;
        num12 = 662;
        if (type == 563)
            num12 = 685;
        vec_y -= 14.0f;
        num15 = 0.0f;
        num16 = 0.5f;
        num13 = 600.0f;
        num10 = 13.0f;
        if (!num36) {
            num13 = 1.0f;
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        }
        if (type == 561) {
            num23 = 0.88f;
            num16 = 0.6f;
            num11 = attack_damage_for_projectiles(sim, 15.0f, 10.0f);
            num10 = 11.5f;
            num13 -= 100.0f;
        }
        if (type == 562) {
            num23 = 0.94f;
            num16 = 0.5f;
            num11 = attack_damage_for_projectiles(sim, 30.0f, 20.0f);
            num10 = 12.2f;
            num13 -= 50.0f;
        }
        if (type == 563) {
            num23 = 1.0f;
            num16 = 0.4f;
            num11 = attack_damage_for_projectiles(sim, 45.0f, 30.0f);
        }
        break;
    }
    case 566:
    case 567: {
        /* Etherian skeleton rising. NPC.cs 47878-47942; CastLightOpen 47880-47881. */
        float sz = vec_len((float)npc->width, (float)npc->height) / 2.0f / 20.0f;
        float num44;
        int32_t k;

        {
            /* DelegateMethods.v3_1 = (0.3, 0.05, 0.45) * 1.5;
             * Utils.PlotTileLine(Top, Bottom, width, CastLightOpen). */
            float tcx = npc->position.x + (float)(npc->width / 2);
            int crc = tr_cast_light_line(sim, tcx, npc->position.y, tcx,
                                         npc->position.y + (float)npc->height, (float)npc->width,
                                         0.3f * 1.5f, 0.05f * 1.5f, 0.45f * 1.5f, 1);
            if (crc != TR_TICK_OK)
                return crc;
        }

        flag21 = 1;
        if (!(npc->local_ai[3] >= 120.0f))
            num24 = 0.0f;
        if (npc->local_ai[3] >= 120.0f) {
            npc->dont_take_damage = 0;
            break;
        }
        npc->dont_take_damage = 1;
        npc->velocity.x = 0.0f;
        flag24 = 1;
        flag20 = 1;
        npc->ai[3] = 0.0f;
        if (npc->local_ai[3] == 0.0f)
            npc->alpha = 255;
        npc->local_ai[3] += 1.0f;
        num44 = npc->local_ai[3];
        if (num44 >= 110.0f) {
            npc->alpha -= 26;
            if (npc->alpha < 0)
                npc->alpha = 0;
        }
        if (num44 >= 100.0f) {
            int32_t num45 = tr_f32_to_i32(npc->local_ai[3]) / 20;

            for (k = 0; k < num45 * 2; k++) {
                if (tr_rng_next_max(&sim->main_rand, 5, 47914u) == 0) {
                    int32_t ds = 6000;
                    float vx = 0.0f, vy = 0.0f, fd;

                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 236, npc->velocity.x * 1.0f, 0.0f, 0, 0,
                                         0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.3f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    fd = nd(sim, 47918u) * 2.0f - 1.0f; /* NextFloatDirection. */
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", fd * 1.0f * 1.25f * sz,
                                              (0.0f - vec_len(vx, vy)) * 1.25f * sz);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else {
            int32_t num48 = tr_f32_to_i32(npc->local_ai[3]) / 10;

            for (k = 0; (float)k < (float)num48 * 1.3f; k++) {
                if (tr_rng_next_max(&sim->main_rand, 5, 47927u) == 0) {
                    int32_t ds = 6000;
                    float vx = 0.0f, vy = 0.0f, fd, f, len, px = 0.0f, py = 0.0f, t, from, lv;

                    rc = tr_npc_dust_new(sim, npc->position.x + (float)(-npc->width / 2),
                                         npc->position.y + 8.0f, npc->width + npc->width,
                                         npc->height, 27, npc->velocity.x * 1.0f, 0.0f, 100, 0,
                                         0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.1f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.1f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* velocity = (NextFloatDirection() * 0.1f, -Length()) * 1.05f
                     * * num49 * NextFloat(). NPC.cs 47931. */
                    fd = nd(sim, 47931u) * 2.0f - 1.0f;
                    len = vec_len(vx, vy);
                    f = nd(sim, 47931u);
                    vx = fd * 0.1f * 1.05f * sz * f;
                    vy = (0.0f - len) * 1.05f * sz * f;
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                    if (rc != TR_TICK_OK)
                        return rc;
                    /* Utils.GetLerpValue(width * 0.75f, 0, |dx|, clamped). Utils.cs 198. */
                    from = (float)npc->width * 0.75f;
                    t = fabsf(px - npc_center_x(npc));
                    if (t < 0.0f)
                        lv = 1.0f;
                    else if (t > from)
                        lv = 0.0f;
                    else
                        lv = (t - from) / (0.0f - from);
                    vy *= lv;
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (num44 > 100.0f && tr_f32_to_i32(num44) % 4 == 0) {
            int32_t gs = 600;
            int32_t gt = tr_rng_next_max(&sim->main_rand, 2, 47940u) == 0 ? 971 : 972;
            float gvx = 0.0f, gvy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, npc->position.x,
                                      npc->position.y + (float)(npc->height / 2), 0.0f, -3.0f,
                                      gt, 0.85f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx * 0.8f, gvy);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 568:
    case 569: {
        /* Etherian Withered Beast. NPC.cs 47707-47775. Sound is
         * presentation (GetActiveSound is null: localAI[1] = Invalid). */
        num5 = 110;
        num24 = 0.16f;
        num25 = 0.7f;
        num23 = 1.4f;
        flag5 = 1;
        num4 = 600.0f;
        flag21 = 1;
        if (!(npc->local_ai[3] >= 60.0f))
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        if (npc->ai[0] == 0.0f)
            npc->local_ai[1] = slot_invalid();
        if (npc->ai[0] != 1.0f)
            break;
        npc->ai[0] += 1.0f;
        if (tr_rng_next_max(&sim->main_rand, 10, 47724u) == 0) {
            int32_t ds = 6000;
            float px, py;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 271, 0.0f, -3.0f, 0, 0, 0, 0, 0, 0.6f, &ds);
            if (rc == TR_TICK_OK) {
                float vx, vy;

                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx / 2.0f, vy);
            }
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py + 4.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->local_ai[1] = slot_invalid();
        npc->local_ai[0] += 1.0f;
        if (npc->local_ai[0] > 60.0f && tr_rng_next_max(&sim->main_rand, 10, 47741u) == 0) {
            float a = (float)tr_rng_next_double(&sim->main_rand, 47742u)
                * (3.14159265358979323846f * 2.0f);
            float r = 400.0f * (0.3f + 0.7f * (float)tr_rng_next_double(&sim->main_rand, 47742u));
            float vx = npc_center_x(npc) + (float)cos((double)a) * r;
            float vy = npc_center_y(npc) + (float)sin((double)a) * r;

            if (!tr_player_worldgen_solid_tile(sim, tr_f32_to_i32(vx) >> 4,
                                               tr_f32_to_i32(vy) >> 4)) {
                /* NewDustPerfect(vec, 27, (0, -3), 0, (255,255,255,127), 1.5f);
                 * velocity = DirectionTo(dust.position) * velocity.Length(). */
                int32_t ds = 6000;
                float dx = vx - npc_center_x(npc), dy = vy - npc_center_y(npc), inv;

                rc = tr_npc_dust_new(sim, vx, vy, 0, 0, 27, 0.0f, 0.0f, 0, 255, 255, 255, 127,
                                     1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", vx, vy);
                inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dx * inv * 3.0f,
                                              dy * inv * 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (sim->world.net_mode != 2) {
            const tr_tick_player_t *mp = player_at(sim, sim->world.my_player);

            if (mp && !mp->dead && mp->active
                && vec_len(pl_center_x(mp) - npc_center_x(npc),
                           pl_center_y(mp) - npc_center_y(npc))
                    < 400.0f
                && !mp->creative_god_mode) {
                rc = tr_player_add_buff(sim, &sim->players[sim->world.my_player], 195, 3, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (npc->ai[1] > 0.0f)
            npc->ai[1] -= 1.0f;
        if (!(npc->ai[1] <= 0.0f))
            break;
        npc->ai[1] = 60.0f;
        if (sim->world.net_mode != 1) {
            int32_t num51 = npc->life_max / 20;

            if (num51 > npc->life_max - npc->life)
                num51 = npc->life_max - npc->life;
            if (num51 > 0) {
                int32_t xmin = -tr_f64_to_i32((double)npc->width * 0.5);
                int32_t xmax = tr_f64_to_i32((double)npc->width * 0.5) + 1;
                int32_t ymin = -tr_f64_to_i32((double)npc->height * 0.5);
                int32_t ymax = tr_f64_to_i32((double)npc->height * 0.5) + 1;

                npc->life += num51;
                /* HealEffect -> CombatText.NewText: two Next draws. */
                if (!tr_tick_cosmetic_server(sim)) { /* CombatText.cs 44; oracle 0123 */
                    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
                    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
                }
                npc->net_update = 1;
            }
        }
        break;
    }
    case 570:
    case 571:
        /* Etherian Drakin. NPC.cs 47537-47572. */
        flag21 = 1;
        flag24 = 1;
        flag12 = 1;
        flag15 = npc->ai[1] > 40.0f;
        num8 = 60;
        num9 = 40;
        if (type == 571 && npc->ai[1] > 10.0f && npc->ai[1] <= 40.0f
            && tr_f32_to_i32(npc->ai[1]) % 6 == 0)
            num9 = tr_f32_to_i32(npc->ai[1]) - 1;
        if (type == 570 && npc->ai[1] > 10.0f && npc->ai[1] <= 40.0f
            && tr_f32_to_i32(npc->ai[1]) % 9 == 0)
            num9 = tr_f32_to_i32(npc->ai[1]) - 1;
        num12 = 671;
        vec_x += (float)(22 * npc->direction);
        num15 = 0.15f;
        num16 = 1.5f;
        num13 = 600.0f;
        num10 = 13.0f;
        num17 = 1;
        num18 = 0.0f;
        if (type == 570)
            num16 = 2.5f;
        num11 = attack_damage_for_projectiles(sim, 35.0f, 25.0f);
        if (type == 571)
            num11 = attack_damage_for_projectiles(sim, 60.0f, 45.0f);
        num23 = 0.77f;
        if (!(npc->local_ai[3] >= 60.0f)) {
            num13 = 1.0f;
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        }
        break;
    case 572:
    case 573: {
        /* Etherian Kobold. NPC.cs 47574-47705. Sounds are presentation;
         * PlayTrackedSound yields SlotId.Invalid on the server. */
        if (npc->local_ai[3] == 0.0f) {
            npc->local_ai[0] = slot_invalid();
            npc->local_ai[1] = slot_invalid();
        }
        flag21 = 1;
        if (npc->ai[1] == 2.0f)
            return kobold_blast(sim, npc);
        if (npc->ai[0] > 0.0f && npc->ai[1] == 0.0f && npc->life > 0) {
            npc->local_ai[0] = slot_invalid();
            npc->local_ai[2] += 1.0f;
            if (npc->local_ai[2] == 30.0f) {
                npc->local_ai[0] = slot_invalid();
                npc->local_ai[1] = slot_invalid();
            }
        }
        if (npc->ai[0] > 0.0f && npc->ai[1] == 1.0f) {
            npc->ai[0] = 0.0f;
            npc->ai[1] = 2.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }
        num23 = 0.88f;
        if (npc->ai[0] == 1.0f)
            npc->ai[1] = 1.0f;
        if (npc->ai[0] == 0.0f && npc->ai[1] == 1.0f) {
            npc->local_ai[0] = slot_invalid();
            npc->local_ai[1] = slot_invalid();
        }
        if (npc->ai[1] > 0.0f && npc->ai[0] == 0.0f) {
            float v3x = npc_center_x(npc) + (float)(npc->sprite_direction * 12);
            float v3y = npc_center_y(npc) + 0.0f;

            flag5 = 1;
            num5 = 40;
            num4 = 64.0f;
            num24 = 0.3f;
            num23 = 4.0f;
            if (tr_rng_next_max(&sim->main_rand, 6, 47667u) == 0) {
                int32_t ds = 6000;
                float sx = (float)tr_rng_next_range(&sim->main_rand, -2, 3, 47668u);
                float sy = (float)tr_rng_next_range(&sim->main_rand, -2, 3, 47668u);

                rc = tr_npc_dust_new(sim, v3x, v3y, 1, 1, 213, sx, sy, 100, 255, 255, 255, 0,
                                     1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(
                        sim, ds, "fadeIn",
                        tr_npc_dust_get_scale(sim, ds) + 1.0f
                            + 0.01f * (float)tr_rng_next_range(&sim->main_rand, 0, 51, 47670u));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds,
                                                  (float)(-npc->sprite_direction) * 1.2f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -3.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 12, 47677u) == 0) {
                /* NewDustPerfect(v3, 6, velocity, 100); customData is a
                 * presentation link to this NPC. */
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, v3x, v3y, 0, 0, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f,
                                     &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", v3x, v3y);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(
                        sim, ds, "velocity", npc->velocity.x,
                        npc->velocity.y
                            - (1.0f + (float)tr_rng_next_double(&sim->main_rand, 47680u)));
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            flag5 = 1;
            num5 = 40;
            num4 = 700.0f;
        }
        if (!(npc->local_ai[3] >= 60.0f))
            num24 = 0.01f + npc->local_ai[3] / 60.0f * 0.05f;
        break;
    }
    case 576:
    case 577: {
        /* Etherian Ogre. NPC.cs 47445-47517. Sounds are presentation. */
        num22 = 700;
        num26 -= 32.0f;
        flag5 = 1;
        num6 = 60;
        num4 = 130.0f;
        num5 = 44;
        flag21 = 1;
        num7 = 0.7f;
        if (npc->local_ai[0] > 0.0f)
            npc->local_ai[0] -= 1.0f;
        if (npc->ai[0] <= 0.0f) {
            float num34 = npc->ai[1];
            float num35 = vec_len(npc_center_x(npc) - aimed_center_x(&target),
                                  npc_center_y(npc) - aimed_center_y(&target));

            if (npc->local_ai[3] >= 60.0f) {
                if (num35 <= num4 + 300.0f && npc->local_ai[0] <= 0.0f) {
                    npc->ai[1] = 2.0f;
                } else if (num35 > num4 + 30.0f) {
                    npc->ai[1] = 1.0f;
                } else if (!(num35 > num4)) {
                    npc->ai[1] = 0.0f;
                    if (num34 == 1.0f)
                        npc->ai[0] = 0.0f;
                }
            }
            if (num34 != npc->ai[1])
                npc->net_update = 1;
        } else if (npc->ai[1] == 2.0f) {
            npc->local_ai[0] = 300.0f;
        }
        switch (tr_f32_to_i32(npc->ai[1])) {
        case 0:
            num5 = 44;
            break;
        case 2:
            num5 = 90;
            num4 = 250.0f;
            flag4 = 1;
            num11 = attack_damage_for_projectiles(sim, 60.0f, 40.0f);
            num9 = 36;
            num = 56;
            num2 = 41;
            num3 = 13.0f;
            flag3 = 1;
            num12 = 683;
            flag15 = 0;
            vec_x = (float)(-npc->direction * 20);
            vec_y = (float)(npc->height / 2 - 1);
            break;
        case 1:
            flag3 = 1;
            num5 = 90;
            num4 = 1000.0f;
            num6 = 240;
            num11 = attack_damage_for_projectiles(sim, 40.0f, 30.0f);
            flag15 = 0;
            vec_x = (float)(npc->direction * 30);
            vec_y = -70.0f;
            num12 = 676;
            break;
        default:
            break;
        }
        if (npc->ai[0] < (float)(-num6))
            npc->ai[0] = (float)(-num6);
        break;
    }
    case 620: {
        /* Blood Eel / Hemogoblin Shark style walker. NPC.cs 47943-48034. Sound
         * is presentation. */
        int day = sim->world.day_time ? 1 : 0;
        int32_t k;

        flag27 = npc->wet ? 1 : 0;
        flag30 = 0;
        flag16 = 1;
        num20 = 150.0f;
        num19 = 20.0f;
        flag21 = !day;
        flag24 = 1;
        flag12 = 1;
        flag15 = npc->ai[1] > 40.0f;
        num8 = 60;
        num9 = 40;
        if (npc->ai[1] > 10.0f && npc->ai[1] <= 40.0f && tr_f32_to_i32(npc->ai[1]) % 5 == 0)
            num9 = tr_f32_to_i32(npc->ai[1]) - 1;
        num12 = 811;
        vec_x -= (float)(4 * npc->direction);
        vec_y -= 20.0f;
        num15 = 0.15f;
        num16 = 2.5f;
        num13 = 600.0f;
        num10 = 13.0f;
        num17 = 1;
        num18 = 0.0f;
        num11 = attack_damage_for_projectiles(sim, 40.0f, 30.0f);
        num23 = 8.0f;
        num24 *= 3.0f;
        num25 = 0.9f;
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        if (npc->alpha == 255) {
            npc->sprite_direction = npc->direction;
            npc->velocity.y = -6.0f;
            npc->net_update = 1;
        }
        for (k = 0; k < (npc->alpha == 255 ? 35 : 0); k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f + nd(sim, 47989u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f + nd(sim, 47990u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.5f,
                                              npc->velocity.y * 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->alpha -= 15;
        if (npc->alpha < 0)
            npc->alpha = 0;
        for (k = 0; k < (npc->alpha != 0 ? 2 : 0); k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 1.0f, 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f + nd(sim, 48001u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f + nd(sim, 48002u) * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                              npc->velocity.y * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 48007u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                                 5, 0.0f, 0.0f, 50, 0, 0, 0, 0, 1.3f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (day) {
            flag12 = 0;
            flag24 = 0;
            flag23 = 1;
        } else {
            float bottom = (float)(target.hit_y + target.hit_h);
            float tcx = (float)(target.hit_x + target.hit_w / 2);

            if (npc->velocity.y != 0.0f || !(bottom < npc->position.y)
                || !(fabsf(npc_center_x(npc) - tcx) < (float)(npc->width * 3))
                || !can_hit_rect(sim, (float)(int32_t)npc->position.x,
                                 (float)(int32_t)npc->position.y, npc->width, npc->height,
                                 (float)target.hit_x, (float)target.hit_y, target.hit_w,
                                 target.hit_h))
                break;
            {
                int32_t num32 = (int32_t)((npc->position.y + (float)npc->height - 16.0f - bottom)
                                          / 16.0f);

                if (num32 < 27) {
                    if (num32 < 11)
                        npc->velocity.y = -11.0f;
                    else if (num32 < 15)
                        npc->velocity.y = -13.0f;
                    else if (num32 < 19)
                        npc->velocity.y = -14.0f;
                    else
                        npc->velocity.y = -15.9f;
                }
            }
        }
        break;
    }
    default:
        return fail_line(sim, 47444);
    }

    if (flag28)
        return fail_line(sim, 48037);

    if (flag29) {
        /* NPC.cs 48056-48086. Dust is presentation; Next is not. */
        if (npc->local_ai[3] == 0.0f)
            npc->alpha = 255;
        if (npc->local_ai[3] < 60.0f) {
            int32_t num53;
            int32_t max_value3 = 5;
            int32_t num55;
            npc->local_ai[3] += 1.0f;
            npc->alpha -= 5;
            if (npc->alpha < 0)
                npc->alpha = 0;
            num53 = tr_f32_to_i32(npc->local_ai[3]) / 10;
            if (type == 576 || type == 577)
                max_value3 = 1;
            for (num55 = 0; num55 < num53; num55++) {
                if (tr_rng_next_max(&sim->main_rand, max_value3, 48078u) == 0) {
                    /* NPC.cs 48079-48083: NewDustDirect on the returned slot. */
                    float num54 = (float)sqrt((double)((float)npc->width * (float)npc->width
                                                       + (float)npc->height
                                                           * (float)npc->height))
                        / 2.0f / 20.0f;
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, 27, npc->velocity.x * 1.0f, 0.0f, 100,
                                         0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.55f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f * num54, 0.1f * num54);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x,
                                                      npc->velocity.y);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (flag27) {
        /* Hemogoblin Shark swimming. NPC.cs 48089-48121 (critters lane).
         * targetData is the struct read before this TargetClosest. */
        const float num28 = 5.0f, num29 = 3.0f, num30 = 8.0f;
        const float amount = 0.05f, amount2 = 0.04f, amount3 = 0.1f;
        npc->no_gravity = 1;
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->collide_x)
            npc->velocity.x = 0.0f - npc->old_velocity.x;
        if (npc->velocity.x != 0.0f)
            npc->direction = npc->direction > 0 ? 1 : npc->direction < 0 ? -1 : 0;
        if (can_hit_rect(sim, npc->position.x, npc->position.y, npc->width, npc->height,
                         target.pos_x, target.pos_y, target.width, target.height)) {
            float vx = target.pos_x + (float)target.width / 2.0f - npc_center_x(npc);
            float vy = target.pos_y + (float)target.height / 2.0f - npc_center_y(npc);
            float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx = vx * inv * num28;
            vy = vy * inv * num28;
            npc->velocity.x = npc->velocity.x + (vx - npc->velocity.x) * amount;
            npc->velocity.y = npc->velocity.y + (vy - npc->velocity.y) * amount;
            return TR_TICK_OK;
        }
        {
            float num56 = num28, vx, vy, inv, am;
            if (npc->velocity.y > 0.0f)
                num56 = num29;
            if (npc->velocity.y < 0.0f)
                num56 = num30;
            vx = (float)npc->direction;
            vy = -1.0f;
            inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx = vx * inv * num56;
            vy = vy * inv * num56;
            am = num56 < num28 ? amount2 : amount3;
            npc->velocity.x = npc->velocity.x + (vx - npc->velocity.x) * am;
            npc->velocity.y = npc->velocity.y + (vy - npc->velocity.y) * am;
        }
        return TR_TICK_OK;
    }

    if ((flag12 || flag5) && npc->ai[0] > 0.0f)
        flag18 = 0;
    if (flag12 && npc->ai[1] > 0.0f)
        flag22 = 1;
    if (flag5 && npc->ai[0] > 0.0f)
        flag22 = 1;

    if (flag5) {
        /* NPC.cs 48134-48160. */
        if (npc->ai[0] < 0.0f) {
            npc->ai[0] += 1.0f;
            flag = 0;
        }
        if (npc->ai[0] == 0.0f && (npc->velocity.y == 0.0f)
            && target.kind != TR_NPC_TARGET_NONE) {
            int hit = can_hit_rect(sim, npc->position.x, npc->position.y,
                                   npc->width, npc->height,
                                   target.pos_x, target.pos_y, target.width, target.height);
            int hit_line = can_hit_line_rect(sim, npc->position.x, npc->position.y,
                                             npc->width, npc->height,
                                             target.pos_x, target.pos_y, target.width,
                                             target.height);
            float dist = vec_len(aimed_center_x(&target) - npc_center_x(npc),
                                 aimed_center_y(&target) - npc_center_y(npc));
            if ((hit || hit_line) && dist < num4) {
                npc->ai[0] = (float)num5;
                npc->net_update = 1;
            }
        }
        if (npc->ai[0] > 0.0f) {
            npc->sprite_direction = npc->direction * num27;
            if (flag7) {
                npc->velocity.x *= num7;
                flag24 = 1;
                flag20 = 1;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
            npc->ai[0] -= 1.0f;
            if (npc->ai[0] == 0.0f) {
                npc->ai[0] = (float)(-num6); /* int negate: never -0.0f */
                npc->net_update = 1;
            }
        }
    }

    if (flag3 && npc->ai[0] > 0.0f) {
        /* NPC.cs 48165-48185: the Ogre's spit and stomp shots. */
        if (flag15) {
            rc = targeting_method(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = get_target_data(sim, npc, &target);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[0] == (float)num9) {
            float v4x = npc_center_x(npc) + vec_x, v4y = npc_center_y(npc) + vec_y;
            float vx = aimed_center_x(&target) - v4x, vy = aimed_center_y(&target) - v4y;
            float v5x, v5y;
            int32_t k;

            vy -= fabsf(vx) * num15;
            safe_normalize(vx, vy, 0.0f, -1.0f, &v5x, &v5y);
            v5x *= num10;
            v5y *= num10;
            for (k = 0; k < num17; k++) {
                float v6x = v5x, v6y = v5y, v7x = v4x, v7y = v4y;
                float rx = (num16 - (0.0f - num16))
                        * (float)tr_rng_next_double(&sim->main_rand, 48175u)
                    + (0.0f - num16);
                float ry = (num16 - (0.0f - num16))
                        * (float)tr_rng_next_double(&sim->main_rand, 48175u)
                    + (0.0f - num16);

                v6x += rx;
                v6y += ry;
                v7x += v5x * num18;
                v7y += v5y * num18;
                if (sim->world.net_mode != 1) {
                    int32_t ps = 1000;

                    rc = tr_projectile_new(sim, v7x, v7y, v6x, v6y, num12, num11, 0.0f,
                                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &ps);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, ps);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    if (flag4 && npc->ai[0] > 0.0f) {
        /* NPC.cs 48187-48193: the Ogre's stomp jump. */
        if (npc->velocity.y != 0.0f && npc->ai[0] < (float)num2)
            npc->ai[0] = (float)num2;
        if (npc->ai[0] == (float)num)
            npc->velocity.y = 0.0f - num3;
    }

    if (!flag17 && flag18) {
        /* NPC.cs 48197-48242. */
        if (npc->velocity.y == 0.0f && npc->velocity.x * (float)npc->direction < 0.0f)
            flag19 = 1;
        if (npc->position.x == npc->old_position.x || npc->ai[3] >= (float)num21 || flag19)
            npc->ai[3] += 1.0f;
        else if (fabsf(npc->velocity.x) > 0.9f && npc->ai[3] > 0.0f)
            npc->ai[3] -= 1.0f;
        if (npc->ai[3] > (float)(num21 * 10))
            npc->ai[3] = 0.0f;
        if (npc->just_hit && !flag30)
            npc->ai[3] = 0.0f;
        {
            int32_t ax = tr_f32_to_i32(npc->position.x);
            int32_t ay = tr_f32_to_i32(npc->position.y);
            if (target.hit_x < ax + npc->width && ax < target.hit_x + target.hit_w
                && target.hit_y < ay + npc->height && ay < target.hit_y + target.hit_h)
                npc->ai[3] = 0.0f;
        }
        if (npc->ai[3] == (float)num21) {
            npc->net_update = 1;
            if (flag30)
            {
                /* NPC.cs 48217-48240: step through the blocker with a puff. */
                float num59 = vec_len((float)npc->width, (float)npc->height) / 2.0f / 20.0f;
                int32_t max4 = (type == 576 || type == 577) ? 1 : 5;
                int32_t k;

                npc->no_gravity = 1;
                npc->no_tile_collide = 1;
                npc->position.x += (float)(npc->direction * npc->width * 2);
                for (k = 0; k < 20; k++) {
                    if (tr_rng_next_max(&sim->main_rand, max4, 48229u) == 0) {
                        int32_t ds = 6000;

                        rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                             npc->width, npc->height, 27,
                                             npc->velocity.x * 1.0f, 0.0f, 100, 0, 0, 0, 0,
                                             1.0f, &ds);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.55f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f * num59,
                                                            3.0f * num59);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.5f);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                }
                return TR_TICK_OK;
            }
        }
    }

    if (!flag20) {
        if (npc->ai[3] < (float)num21 && flag21) {
            /* NPC.cs 48252. PlayTrackedSound is presentation. */
            if (num22 > 0)
                (void)tr_rng_next_max(&sim->main_rand, num22, 48252u);
            {
                int had = has_valid_target(sim, npc);
                rc = targeting_method(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = get_target_data(sim, npc, &target);
                if (rc != TR_TICK_OK)
                    return rc;
                if (had != has_valid_target(sim, npc))
                    npc->net_update = 1;
            }
        } else if (!flag22) {
            if (flag23)
                tr_npc_encourage_despawn(npc, 10); /* NPC.cs 48263 */
            if (npc->velocity.x == 0.0f) {
                if (npc->velocity.y == 0.0f) {
                    npc->ai[2] += 1.0f;
                    if (npc->ai[2] >= 2.0f) {
                        npc->direction *= -1;
                        npc->sprite_direction = npc->direction * num27;
                        npc->ai[2] = 0.0f;
                        npc->net_update = 1;
                    }
                }
            } else if (npc->ai[2] != 0.0f) {
                npc->ai[2] = 0.0f;
                npc->net_update = 1;
            }
            if (npc->direction == 0)
                npc->direction = 1;
        }
    }

    if (!flag24) {
        if (npc->velocity.x < 0.0f - num23 || npc->velocity.x > num23) {
            if (npc->velocity.y == 0.0f) {
                npc->velocity.x *= num25;
                npc->velocity.y *= num25;
            }
        } else if ((npc->velocity.x < num23 && npc->direction == 1)
                   || (npc->velocity.x > 0.0f - num23 && npc->direction == -1)) {
            npc->velocity.x = clamp_f32(npc->velocity.x + num24 * (float)npc->direction,
                                        0.0f - num23, num23);
        }
    }

    if (flag12) {
        /* NPC.cs 48296-48385. vector2 (fixed spread) is null for these
         * types, so the spread is RandomVector2(-num16, num16). */
        if (npc->confused) {
            npc->ai[0] = 0.0f;
        } else {
            if (npc->ai[1] > 0.0f)
                npc->ai[1] -= 1.0f;
            if (npc->just_hit) {
                npc->ai[1] = num19;
                npc->ai[0] = 0.0f;
            }
            if (npc->ai[0] > 0.0f) {
                int flag33 = 1;

                if (flag15) {
                    rc = targeting_method(sim, npc, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = get_target_data(sim, npc, &target);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                if (npc->ai[1] == (float)num9) {
                    float v8x = npc_center_x(npc) + vec_x;
                    float v8y = npc_center_y(npc) + vec_y;
                    float v2x = aimed_center_x(&target) - v8x;
                    float v2y = aimed_center_y(&target) - v8y;
                    float v9x, v9y;
                    int32_t k;

                    v2y -= fabsf(v2x) * num15;
                    safe_normalize(v2x, v2y, 0.0f, -1.0f, &v9x, &v9y);
                    v9x *= num10;
                    v9y *= num10;
                    for (k = 0; k < num17; k++) {
                        float v11x = v9x, v11y = v9y, v10x = v8x, v10y = v8y;
                        float rx = (num16 - (0.0f - num16))
                                * (float)tr_rng_next_double(&sim->main_rand, 48325u)
                            + (0.0f - num16);
                        float ry = (num16 - (0.0f - num16))
                                * (float)tr_rng_next_double(&sim->main_rand, 48325u)
                            + (0.0f - num16);

                        v11x += rx;
                        v11y += ry;
                        v10x += v11x * num18;
                        v10y += v11y * num18;
                        if (sim->world.net_mode != 1) {
                            int32_t ps = 1000;

                            rc = tr_projectile_new(sim, v10x, v10y, v11x, v11y, num12, num11,
                                                   0.0f, sim->world.my_player, 0.0f, 0.0f,
                                                   0.0f, &ps);
                            if (rc == TR_TICK_OK)
                                rc = tr_npc_projectile_from_npc(sim, npc, ps);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    }
                    if (fabsf(v9y) > fabsf(v9x) * 2.0f)
                        npc->ai[0] = v9y > 0.0f ? 1.0f : 5.0f;
                    else if (fabsf(v9x) > fabsf(v9y) * 2.0f)
                        npc->ai[0] = 3.0f;
                    else
                        npc->ai[0] = v9y > 0.0f ? 2.0f : 4.0f;
                    if (flag16)
                        npc->direction = v9x > 0.0f ? 1 : -1;
                }
                if ((npc->velocity.y != 0.0f && !flag14) || npc->ai[1] <= 0.0f) {
                    int flag34 = (num20 != 0.0f && npc->ai[1] <= 0.0f) ? 1 : 0;

                    npc->ai[0] = 0.0f;
                    npc->ai[1] = flag34 ? num20 : 0.0f;
                } else if (!flag13 || (!flag33 && (!flag14 || npc->velocity.y == 0.0f))) {
                    npc->velocity.x *= 0.9f;
                    npc->sprite_direction = npc->direction * num27;
                }
            }
            if ((npc->ai[0] <= 0.0f || flag13) && (npc->velocity.y == 0.0f || flag14)
                && npc->ai[1] <= 0.0f && target.kind != TR_NPC_TARGET_NONE
                && can_hit_rect(sim, npc->position.x, npc->position.y, npc->width,
                                npc->height, target.pos_x, target.pos_y, target.width,
                                target.height)) {
                float v12x = aimed_center_x(&target) - npc_center_x(npc);
                float v12y = aimed_center_y(&target) - npc_center_y(npc);

                if (vec_len(v12x, v12y) < num13) {
                    npc->net_update = 1;
                    npc->velocity.x *= 0.5f;
                    npc->ai[0] = 3.0f;
                    npc->ai[1] = (float)num8;
                    if (fabsf(v12y) > fabsf(v12x) * 2.0f)
                        npc->ai[0] = v12y > 0.0f ? 1.0f : 5.0f;
                    else if (fabsf(v12x) > fabsf(v12y) * 2.0f)
                        npc->ai[0] = 3.0f;
                    else
                        npc->ai[0] = v12y > 0.0f ? 2.0f : 4.0f;
                    if (flag16)
                        npc->direction = v12x > 0.0f ? 1 : -1;
                }
            }
            if (npc->ai[0] <= 0.0f || flag13) {
                int flag35 = vec_len(aimed_center_x(&target) - npc_center_x(npc),
                                     aimed_center_y(&target) - npc_center_y(npc))
                    < num14;

                if (flag35
                    && can_hit_line_rect(sim, npc->position.x, npc->position.y, npc->width,
                                         npc->height, target.pos_x, target.pos_y,
                                         target.width, target.height))
                    npc->ai[3] = 0.0f;
                if (npc->velocity.x < 0.0f - num23 || npc->velocity.x > num23 || flag35) {
                    if (npc->velocity.y == 0.0f)
                        npc->velocity.x *= num25;
                } else if ((npc->velocity.x < num23 && npc->direction == 1)
                           || (npc->velocity.x > 0.0f - num23 && npc->direction == -1)) {
                    npc->velocity.x = clamp_f32(npc->velocity.x + num24 * (float)npc->direction,
                                                0.0f - num23, num23);
                }
            }
        }
    }

    w = &sim->ck->world;
    if (npc->velocity.y == 0.0f) {
        int32_t num62 = tr_f32_to_i32(npc_bottom_y(npc) + 7.0f) / 16;
        int32_t num63 = tr_f32_to_i32(npc->position.x) / 16;
        int32_t num64 = tr_f32_to_i32(npc->position.x + (float)npc->width) / 16;
        int32_t num65;
        for (num65 = num63; num65 <= num64; num65++) {
            int sol;
            num65 = clamp_i32(num65, 0, sim->world.max_tiles_x);
            num62 = clamp_i32(num62, 0, sim->world.max_tiles_y);
            if (!tile_in(w, num65, num62))
                return TR_TICK_OK;
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num65, num62));
            if (sol < 0)
                return fail_line(sim, 48406);
            if (tile_nactive(w, num65, num62) && sol) {
                flag32 = 1;
                break;
            }
        }
    }

    {
        int32_t px = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
        int32_t py = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
        if (tr_worldgen_in_world(px, py, 5, sim->world.max_tiles_x, sim->world.max_tiles_y)
            && !npc->no_gravity) {
            /* NPC.cs 48415-48418: StepUp runs on the tile collision box. */
            tr_vec2_t cpos;
            int32_t cw, chh;
            float v13x, v13y;
            tr_tick_vec2_t keep_pos = npc->position;
            int32_t keep_w = npc->width, keep_h = npc->height;

            tr_npc_tile_collision_params(sim, npc, &cpos, &cw, &chh);
            v13x = npc->position.x - cpos.x;
            v13y = npc->position.y - cpos.y;
            npc->position.x = cpos.x;
            npc->position.y = cpos.y;
            npc->width = cw;
            npc->height = chh;
            rc = step_up_grav1(sim, npc);
            npc->width = keep_w;
            npc->height = keep_h;
            if (rc != TR_TICK_OK) {
                npc->position = keep_pos;
                return rc;
            }
            npc->position.x += v13x;
            npc->position.y += v13y;
        }
    }

    if (flag32) {
        int32_t num66 = tr_f32_to_i32(npc_center_x(npc) + num26 * (float)npc->direction) / 16;
        int32_t num67 = (tr_f32_to_i32(npc_bottom_y(npc)) - 15) / 16;
        int flag36 = (npc->position.y + (float)npc->height - (float)(num67 * 16) > 20.0f) ? 1 : 0;
        int n1, n2, n3, n4, n5, n6;
        int s1, s2, s3, s4, s5, s6;
        if (flag8)
            return fail_line(sim, 48432);
        /* Framing.GetTileSafely: OOB is an empty tile. Framing.cs 411-422. */
        n1 = tile_nactive(w, num66 + npc->direction, num67 + 1);
        n2 = tile_nactive(w, num66, num67 + 1);
        n3 = tile_nactive(w, num66, num67);
        n4 = tile_nactive(w, num66, num67 - 1);
        n5 = tile_nactive(w, num66, num67 - 2);
        n6 = tile_nactive(w, num66, num67 - 3);
        s1 = n1 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66 + npc->direction, num67 + 1)) : 0;
        s2 = n2 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66, num67 + 1)) : 0;
        s3 = n3 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66, num67)) : 0;
        s4 = n4 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66, num67 - 1)) : 0;
        s5 = n5 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66, num67 - 2)) : 0;
        s6 = n6 ? main_tile_solid(sim, (int32_t)tile_type_at(w, num66, num67 - 3)) : 0;
        if (s1 < 0 || s2 < 0 || s3 < 0 || s4 < 0 || s5 < 0 || s6 < 0)
            return fail_line(sim, 48425);
        {
            int32_t num69 = npc->sprite_direction * num27;
            if (npc->velocity.x * (float)num69 > 0.0f) {
                if (npc->height >= 32 && n5 && s5) {
                    npc->net_update = 1;
                    npc->velocity.y = -7.0f;
                    if (n6 && s6)
                        npc->velocity.y = -8.0f;
                } else if (n4 && s4) {
                    npc->velocity.y = -6.0f;
                    npc->net_update = 1;
                } else if (flag36 && n3 && !tile_top_slope(w, num66, num67) && s3) {
                    npc->velocity.y = -5.0f;
                    npc->net_update = 1;
                } else if (flag25 && (!n2 || !s2) && (!n1 || !s1)) {
                    npc->velocity.x *= 1.5f;
                    npc->velocity.y = -8.0f;
                    npc->net_update = 1;
                } else if (flag8) {
                    npc->ai[0] = 0.0f;
                    npc->ai[1] = 0.0f;
                }
                if (npc->velocity.y == 0.0f && flag && npc->ai[3] == 1.0f) {
                    npc->velocity.y = -5.0f;
                    npc->net_update = 1;
                }
            }
            if (flag26)
                return fail_line(sim, 48519);
        }
    } else if (flag8) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
    }

    if (!flag2 || !npc->no_tile_collide)
        return TR_TICK_OK;

    /* NPC.cs 48531-48584. Portal-appear fly when the walker cannot see the target. */
    npc->wet = 0;
    if (flag29) {
        if (npc->alpha < 60)
            npc->alpha += 20;
        npc->local_ai[3] = 40.0f;
    }
    {
        int num70 = (npc->velocity.y == 0.0f) ? 1 : 0;
        if (fabsf(npc_center_x(npc) - aimed_center_x(&target)) > 200.0f) {
            /* NPC.cs 48543-48545. MathHelper.Lerp(velocity.X, direction, 0.05f). */
            npc->direction = (aimed_center_x(&target) > npc_center_x(npc)) ? 1 : -1;
            npc->sprite_direction = npc->direction;
            npc->velocity.x = npc->velocity.x
                + ((float)npc->direction - npc->velocity.x) * 0.05f;
        }
        {
            int32_t num71 = 80;
            int32_t num72 = npc->height;
            float v14x = npc_center_x(npc) - (float)(num71 / 2);
            float v14y = npc->position.y + (float)npc->height - (float)num72;
            int flag40 = 0;
            tr_vec2_t cpos;
            tr_collision_ctx_t ctx;
            int solid;
            if (npc->position.y + (float)npc->height
                < target.pos_y + (float)target.height - 16.0f)
                flag40 = 1;
            memset(&ctx, 0, sizeof(ctx));
            ctx.world = &sim->ck->world;
            ctx.max_tiles_x = sim->world.max_tiles_x;
            ctx.max_tiles_y = sim->world.max_tiles_y;
            cpos.x = v14x;
            cpos.y = v14y;
            solid = tr_collision_solid_collision(&ctx, cpos, num71, num72);
            if (flag40) {
                npc->velocity.y += 0.5f;
            } else if (solid
                       || aimed_center_y(&target) - npc_center_y(npc) < -100.0f
                       || (aimed_center_y(&target) - npc_center_y(npc) < 10.0f
                           && fabsf(aimed_center_x(&target) - npc_center_x(npc)) < 60.0f)) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y = 0.0f;
                if ((double)npc->velocity.y > -0.2)
                    npc->velocity.y -= 0.025f;
                else
                    npc->velocity.y -= 0.2f;
                if (npc->velocity.y < -4.0f)
                    npc->velocity.y = -4.0f;
            } else {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y = 0.0f;
                if ((double)npc->velocity.y < 0.1)
                    npc->velocity.y += 0.025f;
                else
                    npc->velocity.y += 0.5f;
            }
            if (npc->velocity.y > 10.0f)
                npc->velocity.y = 10.0f;
            if (num70)
                npc->velocity.y = 0.0f;
        }
    }
    return TR_TICK_OK;
}
