/* Exact port of Projectile.AI_067_FreakingPirates (ProjAIStyleID.CommonFollow).
 * Oracle: Projectile.cs 22936-22937 dispatch, body 34997-36038.
 * Census types: 393/394/395 Pirate, 500 Crimson Heart, 653 Companion Cube,
 * 758 Vampire Frog, 833/834/835 Storm Tiger, 951 Flinx, 1018 Dirtiest Block.
 *
 * This lane names Pirate Minion 393, 394, and 395 and the light pets 500,
 * 653 and 1018. Other census types fail closed. Dust.NewDust and Gore.NewGore are netMode==2 culled; this oracle
 * runs netMode 0, so the pirate puff is fail-closed until a fixture reaches
 * localAI[0] >= Next(900, 1200). Lighting and PlaySound are skipped under
 * Main.dedServ.
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/collision_tile.h"
#include "terraria/light.h"
#include "terraria/player/player.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style67_types[] = { 393, 394, 395, 500, 653, 758, 833, 834, 835, 951, 1018 };

int tr_projectile_style67_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style67_types) / sizeof(k_style67_types[0]); i++) {
        if (k_style67_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_067 Projectile.cs %d", line);
}

static tr_tick_player_t *owner_player(tr_tick_sim_t *sim,
                                      const tr_tick_projectile_t *proj)
{
    int32_t owner;
    if (!sim || !proj)
        return NULL;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[owner];
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    return tile_active(w, x, y) && !tile_actuated(w, x, y);
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (int)((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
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
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

/* WorldGen.SolidTile noDoors=false. Catch OOB / null as false. WorldGen.cs 51917. */
static int wg_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t type;
    if (!tile_in(w, x, y))
        return 0;
    if (!tile_nactive(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (!main_tile_solid(sim, type))
        return 0;
    if (main_tile_solid_top(sim, type))
        return 0;
    if (tile_half(w, x, y))
        return 0;
    if (tile_slope(w, x, y) != 0)
        return 0;
    return 1;
}

static tr_tick_vec2_t entity_center(tr_tick_vec2_t pos, int32_t w, int32_t h)
{
    /* Entity.Center. Entity.cs 89-90. Integer half-size. */
    tr_tick_vec2_t c;
    c.x = pos.x + (float)(w / 2);
    c.y = pos.y + (float)(h / 2);
    return c;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_dist(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int fsign(float x)
{
    /* Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    /* Vector2.Normalize. FNA Vector2.cs 712-717. Length is >= 60 on this path. */
    float val;
    tr_tick_vec2_t o;
    val = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y)));
    o.x = v.x * val;
    o.y = v.y * val;
    return o;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-216. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
    if (npc->active && npc->chaseable && npc->life_max > 5
        && !npc->dont_take_damage && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
}

static int can_hit(tr_tick_sim_t *sim,
                   tr_tick_vec2_t a, int32_t aw, int32_t ah,
                   tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int can_hit_line(tr_tick_sim_t *sim,
                        tr_tick_vec2_t a, int32_t aw, int32_t ah,
                        tr_tick_vec2_t b, int32_t bw, int32_t bh)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, a.x, a.y, aw, ah, b.x, b.y, bw, bh);
}

static int solid_collision(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                           int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;
    fill_ctx(sim, &ctx);
    p.x = pos.x;
    p.y = pos.y;
    return tr_collision_solid_collision(&ctx, p, w, h);
}

static tr_tick_vec2_t tile_collision(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                                     tr_tick_vec2_t vel, int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;
    tr_vec2_t v;
    tr_vec2_t clipped;
    tr_tick_vec2_t out;
    fill_ctx(sim, &ctx);
    p.x = pos.x;
    p.y = pos.y;
    v.x = vel.x;
    v.y = vel.y;
    clipped = tr_collision_tile_collision(&ctx, p, v, w, h, 0, 0, 1);
    out.x = clipped.x;
    out.y = clipped.y;
    return out;
}

static void ext_search_up3(tr_tick_sim_t *sim, float topx, float topy, tr_tick_vec2_t *out)
{
    /* WorldUtils.Find(Top.ToTileCoordinates(), Searches.Up(3) + NotNull +
     * IsSolid): first tile going up whose IsSolid holds (InWorld(x, y, 10),
     * active and Main.tileSolid). Found point -> ToWorldCoordinates (+8, +8). */
    int32_t x = (int32_t)(topx / 16.0f), y = (int32_t)(topy / 16.0f), i;
    const tr_world_t *w = &sim->ck->world;

    for (i = 0; i < 3; i++) {
        int32_t yy = y - i;

        if (x >= 10 && yy >= 10 && x < sim->world.max_tiles_x - 10
            && yy < sim->world.max_tiles_y - 10 && tile_active(w, x, yy)
            && sim->world.tile_solid[tile_type_at(w, x, yy)]) {
            out->x = (float)(x * 16) + 8.0f;
            out->y = (float)(yy * 16) + 8.0f;
            return;
        }
    }
}

static int can_hit_with_own_body(tr_tick_sim_t *sim,
                                 const tr_tick_projectile_t *proj,
                                 const tr_tick_npc_t *npc)
{
    /* Projectile.CanHitWithOwnBody. Projectile.cs 10157-10182. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;
    int flag;

    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    if (vec_dist(pc, nc) > proj->owner_hit_check_distance)
        return 0;
    a.x = pc.x + (float)(proj->direction * proj->width / 2);
    a.y = pc.y + (float)(-(proj->height / 3));
    b.x = nc.x;
    b.y = nc.y + (float)(-(npc->height / 3));
    flag = can_hit(sim, proj->position, proj->width, proj->height,
                   npc->position, npc->width, npc->height)
        || can_hit_line(sim, a, 0, 0, b, 0, 0)
        || can_hit_line(sim, a, 0, 0, nc, 0, 0);
    a.y = pc.y;
    b.x = nc.x;
    b.y = nc.y + (float)(npc->height / 3);
    flag = flag || can_hit_line(sim, a, 0, 0, b, 0, 0);
    if (tr_proj_sets_extended_can_hit_check_range_bits(proj->type) != 0 && !flag) {
        /* ExtendedCanHitCheckRange 48 and ExtendedCanHitCheckSearch Up(3) for
         * 833-835 (ProjectileID.cs 437-451). Projectile.cs 10163-10180. */
        float num = 48.0f;
        tr_tick_vec2_t p1, p2;

        p1.x = proj->position.x + (float)(proj->width / 2);
        p1.y = proj->position.y + (0.0f - num);
        p2.x = npc->position.x + (float)(npc->width / 2);
        p2.y = npc->position.y + (0.0f - num);
        ext_search_up3(sim, proj->position.x + (float)(proj->width / 2), proj->position.y, &p1);
        ext_search_up3(sim, npc->position.x + (float)(npc->width / 2), npc->position.y, &p2);
        flag = can_hit_line(sim, p1, 0, 0, p2, 0, 0);
    }
    return flag ? 1 : 0;
}

static int can_hit_with_melee_weapon(tr_tick_sim_t *sim,
                                     const tr_tick_projectile_t *proj,
                                     const tr_tick_player_t *pl,
                                     const tr_tick_npc_t *npc)
{
    /* Projectile.CanHitWithMeleeWeapon. Projectile.cs 10146-10154. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t plc;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;
    tr_tick_vec2_t d;

    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    plc = entity_center(pl->position, pl->width, pl->height);
    if (vec_dist(pc, nc) > proj->owner_hit_check_distance)
        return 0;
    a.x = plc.x + (float)(pl->direction * pl->width / 2);
    a.y = plc.y + pl->grav_dir * (float)(-pl->height) / 3.0f;
    b.x = nc.x;
    b.y = nc.y + (float)(-(npc->height / 3));
    if (can_hit(sim, pl->position, pl->width, pl->height,
                npc->position, npc->width, npc->height)
        || can_hit_line(sim, a, 0, 0, b, 0, 0)
        || can_hit_line(sim, a, 0, 0, nc, 0, 0))
        return 1;
    d.x = plc.x + (float)(pl->direction * pl->width / 2);
    d.y = plc.y;
    b.x = nc.x;
    b.y = nc.y + (float)(npc->height / 3);
    return can_hit_line(sim, d, 0, 0, b, 0, 0);
}

static int is_in_range(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                       const tr_tick_player_t *pl, const tr_tick_npc_t *npc,
                       float max_distance, float *my_distance,
                       float *player_distance, int *closer_is_me)
{
    /* Projectile.IsInRangeOfMeOrMyOwner. Projectile.cs 36120-36134. */
    tr_tick_vec2_t pc;
    tr_tick_vec2_t nc;
    tr_tick_vec2_t plc;
    int hit;
    float inf;

    inf = INFINITY;
    pc = entity_center(proj->position, proj->width, proj->height);
    nc = entity_center(npc->position, npc->width, npc->height);
    plc = entity_center(pl->position, pl->width, pl->height);
    *my_distance = vec_dist(nc, pc);
    if (*my_distance < max_distance) {
        hit = can_hit_with_own_body(sim, proj, npc);
        if (hit < 0)
            return hit;
        if (!hit)
            *my_distance = inf;
    }
    *player_distance = vec_dist(nc, plc);
    if (*player_distance < max_distance) {
        if (!can_hit_with_melee_weapon(sim, proj, pl, npc))
            *player_distance = inf;
    }
    *closer_is_me = *my_distance < *player_distance ? 1 : 0;
    if (*closer_is_me)
        return *my_distance <= max_distance ? 1 : 0;
    return *player_distance <= max_distance ? 1 : 0;
}

static int minion_find_target(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                              const tr_tick_player_t *pl, int start_attack_range,
                              int32_t *attack_target)
{
    /* Projectile.Minion_FindTargetInRange. Projectile.cs 34889-34916.
     * AI_067_CustomEliminationCheck_Pirates always returns true. 34919. */
    float num;
    float num2;
    float num3;
    int32_t i;
    int32_t owner_target;
    int rc;
    float my_d;
    float pl_d;
    int closer;

    num = (float)start_attack_range;
    num2 = num;
    num3 = num;
    owner_target = pl->minion_attack_target_npc;
    if (owner_target >= 0 && owner_target < TR_TICK_CS_MAX_NPCS
        && owner_target < sim->npc_count) {
        const tr_tick_npc_t *n = &sim->npcs[owner_target];
        if (npc_can_be_chased(n)) {
            rc = is_in_range(sim, proj, pl, n, num, &my_d, &pl_d, &closer);
            if (rc < 0)
                return rc;
            if (rc) {
                *attack_target = n->who_am_i;
                return TR_TICK_OK;
            }
        }
    }
    if (*attack_target >= 0)
        return TR_TICK_OK;
    for (i = 0; i < TR_TICK_CS_MAX_NPCS; i++) {
        const tr_tick_npc_t *n;
        int body;
        if (i >= sim->npc_count)
            break;
        n = &sim->npcs[i];
        if (!npc_can_be_chased(n))
            continue;
        rc = is_in_range(sim, proj, pl, n, num, &my_d, &pl_d, &closer);
        if (rc < 0)
            return rc;
        if (!rc)
            continue;
        body = can_hit_with_own_body(sim, proj, n);
        if (body < 0)
            return body;
        if (!body)
            continue;
        *attack_target = i;
        num = closer ? my_d : pl_d;
        if (num2 > my_d)
            num2 = my_d;
        if (num3 > pl_d)
            num3 = pl_d;
        num = num2 > num3 ? num2 : num3;
    }
    return TR_TICK_OK;
}

/* Collision.StepUp gravDir=1, holdsMatching=false, specialChecksMode=0.
 * Collision.cs 2588-2684. */
static int collision_step_up(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num;
    tr_tick_vec2_t vector;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int32_t j;
    int32_t i;
    int32_t t;
    int32_t t2;
    int s;
    float cx;
    float num5;
    float num6;

    if (proj->velocity.x < 0.0f)
        num = -1;
    else if (proj->velocity.x > 0.0f)
        num = 1;
    else
        num = 0;
    vector = proj->position;
    vector.x += proj->velocity.x;
    num2 = tr_f32_to_i32((vector.x + (float)(proj->width / 2)
                          + (float)((proj->width / 2 + 1) * num)) / 16.0f);
    num3 = tr_f32_to_i32((vector.y + (float)proj->height - 1.0f) / 16.0f);
    num4 = proj->height / 16 + ((proj->height % 16 != 0) ? 1 : 0);
    flag = 1;
    flag2 = 1;
    if (!tr_worldgen_in_world(num2, num3, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    for (i = 1; i < num4 + 2; i++) {
        if (!tr_worldgen_in_world(num2, num3 - i, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y))
            return TR_TICK_OK;
    }
    if (!tr_worldgen_in_world(num2 - num, num3 - num4, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;
    for (j = 2; j < num4 + 1; j++) {
        if (!tr_worldgen_in_world(num2, num3 - j, 0, sim->world.max_tiles_x,
                                  sim->world.max_tiles_y))
            return TR_TICK_OK;
        t = (int32_t)tile_type_at(w, num2, num3 - j);
        flag = flag && (!tile_nactive(w, num2, num3 - j)
                        || !main_tile_solid(sim, t)
                        || main_tile_solid_top(sim, t));
    }
    t = (int32_t)tile_type_at(w, num2 - num, num3 - num4);
    flag2 = flag2 && (!tile_nactive(w, num2 - num, num3 - num4)
                      || !main_tile_solid(sim, t)
                      || main_tile_solid_top(sim, t));
    flag3 = 1;
    flag4 = 1;
    if (!tr_worldgen_in_world(num2, num3 - 1, 0, sim->world.max_tiles_x,
                              sim->world.max_tiles_y)
        || !tr_worldgen_in_world(num2, num3 - (num4 + 1), 0,
                                 sim->world.max_tiles_x, sim->world.max_tiles_y))
        return TR_TICK_OK;
    t = (int32_t)tile_type_at(w, num2, num3 - 1);
    t2 = (int32_t)tile_type_at(w, num2, num3 - (num4 + 1));
    s = tile_slope(w, num2, num3 - 1);
    cx = proj->position.x + (float)(proj->width / 2);
    flag3 = flag3 && (!tile_nactive(w, num2, num3 - 1)
                      || !main_tile_solid(sim, t)
                      || main_tile_solid_top(sim, t)
                      || (s == 1 && cx > (float)(num2 * 16))
                      || (s == 2 && cx < (float)(num2 * 16 + 16))
                      || (tile_half(w, num2, num3 - 1)
                          && (!tile_nactive(w, num2, num3 - (num4 + 1))
                              || !main_tile_solid(sim, t2)
                              || main_tile_solid_top(sim, t2))));
    t = (int32_t)tile_type_at(w, num2, num3);
    t2 = (int32_t)tile_type_at(w, num2, num3 - 1);
    s = tile_slope(w, num2, num3);
    flag4 = flag4 && ((tile_nactive(w, num2, num3)
                       && (!tile_top_slope(w, num2, num3)
                           || (s == 1 && cx < (float)(num2 * 16))
                           || (s == 2 && cx > (float)(num2 * 16 + 16)))
                       && (!tile_top_slope(w, num2, num3)
                           || proj->position.y + (float)proj->height
                              > (float)(num3 * 16))
                       && (main_tile_solid(sim, t)
                           && !main_tile_solid_top(sim, t)))
                      || (tile_half(w, num2, num3 - 1)
                          && tile_nactive(w, num2, num3 - 1)));
    flag4 = flag4 && (!main_tile_solid_top(sim, t)
                      || !main_tile_solid_top(sim, t2));
    if (!((float)(num2 * 16) < vector.x + (float)proj->width)
        || !((float)(num2 * 16 + 16) > vector.x))
        return TR_TICK_OK;
    if (!(flag4 && flag3 && flag && flag2))
        return TR_TICK_OK;
    num5 = (float)(num3 * 16);
    if (tile_half(w, num2, num3 - 1))
        num5 -= 8.0f;
    else if (tile_half(w, num2, num3))
        num5 += 8.0f;
    if (!(num5 < vector.y + (float)proj->height))
        return TR_TICK_OK;
    num6 = vector.y + (float)proj->height - num5;
    if ((double)num6 <= 16.1) {
        proj->gfx_off_y += proj->position.y + (float)proj->height - num5;
        proj->position.y = num5 - (float)proj->height;
        if (num6 < 9.0f)
            proj->step_speed = 1.0f;
        else
            proj->step_speed = 2.0f;
    }
    return TR_TICK_OK;
}

static int jump_over_tiles(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           int32_t num39)
{
    /* Projectile.cs 35757-35788. try/catch sets Y = -9.1f; SolidTile catches
     * OOB itself so the catch is unused on this path. */
    const tr_world_t *w = &sim->ck->world;
    int32_t k;
    int32_t num44;
    int32_t num45;
    uint16_t t;

    for (k = 0; k < 3; k++) {
        num44 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
        if (k == 0)
            num44 = tr_f32_to_i32(proj->position.x) / 16;
        if (k == 2)
            num44 = tr_f32_to_i32(proj->position.x + (float)proj->width) / 16;
        num45 = tr_f32_to_i32(proj->position.y + (float)proj->height) / 16;
        if (!tile_in(w, num44, num45))
            continue;
        t = tile_type_at(w, num44, num45);
        if (!wg_solid_tile(sim, num44, num45)
            && !tile_half(w, num44, num45)
            && tile_slope(w, num44, num45) <= 0
            && (!tr_tile_sets_platforms((int32_t)t)
                || !tile_active(w, num44, num45)
                || tile_actuated(w, num44, num45)))
            continue;
        num44 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
        num45 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
        num44 += num39;
        num44 += tr_f32_to_i32(proj->velocity.x);
        if (!wg_solid_tile(sim, num44, num45 - 1)
            && !wg_solid_tile(sim, num44, num45 - 2))
            proj->velocity.y = -5.1f;
        else if (!wg_solid_tile(sim, num44, num45 - 2))
            proj->velocity.y = -7.1f;
        else if (wg_solid_tile(sim, num44, num45 - 5))
            proj->velocity.y = -11.1f;
        else if (wg_solid_tile(sim, num44, num45 - 4))
            proj->velocity.y = -10.1f;
        else
            proj->velocity.y = -9.1f;
    }
    return TR_TICK_OK;
}

static const float k_pi = (float)3.14159265358979323846;

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_pi * 2.0f);
    if (angle <= -k_pi)
        return angle + k_pi * 2.0f;
    if (angle > k_pi)
        return angle - k_pi * 2.0f;
    return angle;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1176. */
    float d;
    cur = wrap_angle(cur);
    target = wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    d = target - cur;
    if (d > max_change)
        d = max_change;
    if (d < 0.0f - max_change)
        d = 0.0f - max_change;
    return wrap_angle(cur + d);
}

static tr_tick_vec2_t rotated_by(float x, float y, double rad)
{
    /* Utils.RotatedBy around Vector2.Zero. Utils.cs 966-974. */
    float c = (float)cos(rad);
    float s = (float)sin(rad);
    tr_tick_vec2_t o;
    o.x = x * c - y * s;
    o.y = x * s + y * c;
    return o;
}

static tr_tick_vec2_t rotated_by_random(tr_tick_sim_t *sim, float x, float y,
                                        double max_radians, uint32_t site)
{
    /* Utils.RotatedByRandom. Utils.cs 988 (include/terraria/rotate.h). */
    return tr_rotated_by_random(sim, x, y, max_radians, site);
}

static int new_dust(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h,
                    int32_t type, float sx, float sy, float scale, int32_t *slot)
{
    *slot = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, 0, 0, 0, 0, 0, scale, slot);
}

static int heart_update(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Crimson Heart 500 light, frames and dust. Projectile.cs 35167-35185;
     * the dust shader is visual only. */
    int32_t num6 = 6;
    int32_t ds;
    tr_tick_vec2_t c;
    tr_tick_vec2_t v2;
    tr_tick_vec2_t dv;
    int rc;

    /* Lighting.AddLight(base.Center, 0.9f, 0.1f, 0.3f). Projectile.cs 35168. */
    rc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                          proj->position.y + (float)(proj->height / 2), 0.9f, 0.1f, 0.3f);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->frame == 0 || proj->frame == 2)
        num6 = 12;
    if (++proj->frame_counter >= num6) {
        proj->frame_counter = 0;
        if (++proj->frame >= sim->world.proj_frames[proj->type])
            proj->frame = 0;
    }
    proj->rotation += proj->velocity.x / 20.0f;
    v2 = rotated_by(0.0f, -1.0f, (double)proj->rotation);
    v2 = rotated_by(v2.x, v2.y, (double)((float)proj->direction * 0.2f));
    c = entity_center(proj->position, proj->width, proj->height);
    rc = new_dust(sim, c.x + v2.x * 10.0f - 4.0f, c.y + v2.y * 10.0f - 4.0f, 0, 0, 5,
                  v2.x, v2.y, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    (void)tr_npc_dust_set_f32(sim, ds, "scale", 1.0f);
    dv = rotated_by_random(sim, v2.x, v2.y, 0.7853981852531433, 35183u);
    (void)tr_npc_dust_set_vec2(sim, ds, "velocity", dv.x * 3.5f, dv.y * 3.5f);
    (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return TR_TICK_OK;
}

static float color_len(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Lighting.GetColor(x, y).ToVector3().Length(). */
    uint8_t r;
    uint8_t g;
    uint8_t bl;
    float fr;
    float fg;
    float fb;
    tr_light_get_color_rgb(sim, x, y, &r, &g, &bl);
    fr = (float)r / 255.0f;
    fg = (float)g / 255.0f;
    fb = (float)bl / 255.0f;
    return (float)sqrt((double)(fr * fr + fg * fg + fb * fb));
}

static int cube_update(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Companion Cube 653. Projectile.cs 35191-35235. */
    const tr_world_t *w = &sim->ck->world;
    int flag7 = proj->owner >= 0 && proj->owner < 255;
    float *cool = NULL;
    tr_tick_vec2_t c;
    int32_t tx;
    int32_t ty;
    int lava = 0;
    int rc;

    proj->rotation += proj->velocity.x / 20.0f;
    if (flag7) {
        cool = &sim->world.projectile_companion_cube_scream_cooldown[proj->owner];
        *cool -= 1.0f;
        if (*cool < 0.0f)
            *cool = 0.0f;
    }
    /* Framing.GetTileSafely(Vector2). */
    c = entity_center(proj->position, proj->width, proj->height);
    tx = tr_f32_to_i32(c.x / 16.0f);
    ty = tr_f32_to_i32(c.y / 16.0f);
    if (tile_in(w, tx, ty)) {
        size_t id = tr_tile_id(w, tx, ty);
        lava = w->liquid[id].amount > 0
            && (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_LAVA;
    }
    if (lava)
        proj->local_ai[0] += 1.0f;
    else
        proj->local_ai[0] -= 1.0f;
    if (proj->local_ai[0] < 0.0f)
        proj->local_ai[0] = 0.0f;
    if (proj->local_ai[0] > 20.0f)
        proj->local_ai[0] = 20.0f;
    if (proj->local_ai[0] >= 20.0f) {
        if (flag7 && *cool == 0.0f) {
            *cool = 3600.0f;
            /* PlaySound argument draws Next(10). Projectile.cs 35210. */
            (void)tr_rng_next_max(&sim->main_rand, 10, 35208u);
        }
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (flag7 && proj->owner == sim->world.my_player && sim->world.net_mode != 2) {
        /* Darkness hurt. Projectile.cs 35216-35234. */
        tr_tick_player_t *pl = &sim->players[proj->owner];
        tr_tick_vec2_t plc = entity_center(pl->position, pl->width, pl->height);
        float l3 = color_len(sim, tr_f32_to_i32(c.x) / 16, tr_f32_to_i32(c.y) / 16);
        float l4 = color_len(sim, tr_f32_to_i32(plc.x) / 16, tr_f32_to_i32(plc.y) / 16);
        if (l3 < 0.15f && l4 < 0.15f)
            proj->local_ai[1] += 1.0f;
        else if (proj->local_ai[1] > 0.0f)
            proj->local_ai[1] -= 1.0f;
        if (proj->local_ai[1] < -3600.0f)
            proj->local_ai[1] = -3600.0f;
        if (proj->local_ai[1] > 120.0f)
            proj->local_ai[1] = 120.0f;
        if (proj->local_ai[1] > (float)tr_rng_next_range(&sim->main_rand, 30, 120, 35225u)
            && !pl->immune && pl->velocity.x == 0.0f && pl->velocity.y == 0.0f) {
            if (tr_rng_next_max(&sim->main_rand, 5, 35226u) == 0) {
                proj->local_ai[1] = -600.0f;
            } else {
                double dealt = 0.0;
                sim->death_other_reason_plus1 = 7; /* PlayerDeathReason.ByOther(6). */
                rc = tr_player_hurt(sim, pl, 3, 0, -1, 1, &dealt);
                sim->death_other_reason_plus1 = 0;
                if (rc != TR_TICK_OK)
                    return rc;
                pl->immune = 0;
                pl->immune_time = 0;
                proj->local_ai[1] = (float)(-300 + tr_rng_next_max(&sim->main_rand, 30, 35234u) * -10);
            }
        }
    }
    return TR_TICK_OK;
}

static int hitbox_intersects(const tr_tick_projectile_t *p, const tr_tick_npc_t *n)
{
    /* Entity.Hitbox.Intersects(npc.Hitbox). */
    int32_t px = tr_f32_to_i32(p->position.x), py = tr_f32_to_i32(p->position.y);
    int32_t nx = tr_f32_to_i32(n->position.x), ny = tr_f32_to_i32(n->position.y);

    return px < nx + n->width && nx < px + p->width && py < ny + n->height
        && ny < py + p->height;
}

static int tiger_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage || npc->friendly)
        return 0;
    return !npc->immortal;
}

static int tiger_ai5(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t attack_target,
                     int32_t num, int tiger4)
{
    /* Projectile.cs 35276-35335. */
    const tr_tick_player_t *pl = &sim->players[proj->owner];
    const tr_tick_npc_t *n;
    float a, b;
    int c, in_range;
    int32_t ptx, pty, num10 = 0, num11;
    float topx, topy, num16, v5x, v5y, len;

    if (attack_target < 0) {
        proj->ai[0] = 0.0f;
        proj->ai[1] = 0.0f;
        return TR_TICK_OK;
    }
    n = &sim->npcs[attack_target];
    in_range = is_in_range(sim, proj, pl, n, (float)num, &a, &b, &c);
    if (in_range < 0)
        return in_range;
    if (!in_range) {
        proj->ai[0] = 0.0f;
        proj->ai[1] = 0.0f;
        return TR_TICK_OK;
    }
    topx = n->position.x + (float)(n->width / 2);
    topy = n->position.y;
    ptx = (int32_t)(topx / 16.0f);
    pty = (int32_t)(topy / 16.0f);
    num11 = pty;
    while (num10 < 15) {
        if (!tile_in(&sim->ck->world, ptx, num11) || tile_active(&sim->ck->world, ptx, num11))
            break;
        num10++;
        num11++;
    }
    if (num10 < 15 / 2) {
        proj->ai[0] = 0.0f;
        proj->ai[1] = 0.0f;
        return TR_TICK_OK;
    }
    if (hitbox_intersects(proj, n) && proj->velocity.y >= 0.0f) {
        proj->velocity.y = -8.0f;
        proj->velocity.x = (float)(proj->direction * 10);
    }
    num16 = (float)cos(sim->world.time_for_visual_effects / (double)40.0f * 6.2831854820251465);
    if (num16 > 0.0f)
        num16 *= -1.0f;
    num16 *= 40.0f;
    topy += num16;
    v5x = topx - (proj->position.x + (float)(proj->width / 2));
    v5y = topy - (proj->position.y + (float)(proj->height / 2));
    len = (float)sqrt((double)(v5x * v5x + v5y * v5y));
    if (len > 20.0f) {
        /* SafeNormalize(Vector2.Zero) * 20. */
        if (len != 0.0f && len == len) {
            v5x *= 1.0f / len;
            v5y *= 1.0f / len;
        } else {
            v5x = 0.0f;
            v5y = 0.0f;
        }
        v5x *= 20.0f;
        v5y *= 20.0f;
    }
    {
        /* Utils.MoveTowards(velocity, vector5, 4f). */
        float dx = v5x - proj->velocity.x, dy = v5y - proj->velocity.y;
        float dl = (float)sqrt((double)(dx * dx + dy * dy));

        if (dl < 4.0f) {
            proj->velocity.x = v5x;
            proj->velocity.y = v5y;
        } else {
            if (dl != 0.0f && dl == dl) {
                dx *= 1.0f / dl;
                dy *= 1.0f / dl;
            } else {
                dx = 0.0f;
                dy = 0.0f;
            }
            proj->velocity.x += dx * 4.0f;
            proj->velocity.y += dy * 4.0f;
        }
    }
    proj->frame = tiger4 ? 10 : 8;
    proj->rotation += 0.6f * (float)proj->sprite_direction;
    return TR_TICK_OK;
}

static int tiger_special_attack(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                                const tr_tick_player_t *pl, int *out)
{
    /* Projectile.AI_067_TigerSpecialAttack. Projectile.cs 34921-34995. */
    int32_t list[200], cnt = 0, i, j;
    float list2x[202], list2y[202];
    int32_t cnt2 = 0;
    float pcx = pl->position.x + (float)(pl->width / 2);
    float pcy = pl->position.y + (float)(pl->height / 2);
    int32_t rx = (int32_t)(pcx - 1600.0f / 2.0f), ry = (int32_t)(pcy - 800.0f / 2.0f);
    int32_t num = pl->owned_projectile_counts[831] + 1;
    int32_t n2, n3 = -1, num2 = 0;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    float v2x, v2y, num3, num4 = 0.0f;
    tr_tick_vec2_t lp;

    *out = 0;
    for (i = 0; i < 200 && i < sim->npc_count; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        int32_t nx = tr_f32_to_i32(n->position.x), ny = tr_f32_to_i32(n->position.y);

        if (tiger_chased(n) && nx < rx + 1600 && rx < nx + n->width && ny < ry + 800
            && ry < ny + n->height)
            list[cnt++] = i;
    }
    if (cnt == 0)
        return TR_TICK_OK;
#define NCX(k) (sim->npcs[k].position.x + (float)(sim->npcs[k].width / 2))
#define NCY(k) (sim->npcs[k].position.y + (float)(sim->npcs[k].height / 2))
#define DST(ax, ay, bx, by) ((float)sqrt((double)(((ax) - (bx)) * ((ax) - (bx)) + ((ay) - (by)) * ((ay) - (by)))))
    j = 0;
    for (i = 1; i < cnt; i++)
        if (DST(NCX(list[j]), NCY(list[j]), pcx, pcy) > DST(NCX(list[i]), NCY(list[i]), pcx, pcy))
            j = i;
    n2 = list[j];
    for (i = j; i + 1 < cnt; i++)
        list[i] = list[i + 1];
    cnt--;
    if (cnt > 0) {
        j = 0;
        for (i = 1; i < cnt; i++)
            if (DST(cx, cy, NCX(list[j]), NCY(list[j])) > DST(cx, cy, NCX(list[i]), NCY(list[i])))
                j = i;
        n3 = list[j];
        for (i = j; i + 1 < cnt; i++)
            list[i] = list[i + 1];
        cnt--;
    }
    if (n3 >= 0) {
        list2x[cnt2] = NCX(n3);
        list2y[cnt2++] = NCY(n3);
    }
    while (cnt > 0 && cnt2 < num - 1) {
        int32_t index = tr_rng_next_max(&sim->main_rand, cnt, 34957u);
        int32_t k = list[index];
        float m = 4.0f * (float)(num2 + 1);

        list2x[cnt2] = NCX(k) + sim->npcs[k].velocity.x * m;
        list2y[cnt2++] = NCY(k) + sim->npcs[k].velocity.y * m;
        for (i = index; i + 1 < cnt; i++)
            list[i] = list[i + 1];
        cnt--;
        num2++;
    }
    list2x[cnt2] = NCX(n2);
    list2y[cnt2++] = NCY(n2);
    lp.x = list2x[cnt2 - 1] - (float)proj->width / 2.0f;
    lp.y = list2y[cnt2 - 1] - (float)proj->height / 2.0f;
    if (solid_collision(sim, lp, proj->width, proj->height)) {
        list2x[cnt2] = pcx;
        list2y[cnt2++] = pcy;
    }
#undef NCX
#undef NCY
#undef DST
    v2x = cx;
    v2y = cy;
    num3 = (float)(20 < 30 / cnt2 ? 20 : 30 / cnt2);
    for (i = 0; i < cnt2; i++) {
        float v3x = list2x[i], v3y = list2y[i];
        float v4x, v4y;
        double cap;
        int32_t num6, ps = 1000;
        size_t pk = (size_t)(proj - sim->projectiles);
        int rc;

        v3x += v2x < v3x ? 20.0f : -20.0f;
        v4x = v3x - v2x;
        v4y = v3y - v2y;
        cap = 4.0 + ceil((double)((float)sqrt((double)(v4x * v4x + v4y * v4y)) / 50.0f));
        num6 = (int32_t)((double)num3 < cap ? (double)num3 : cap);
        if (num6 < 5)
            num6 = 5;
        /* NewProjectile(source, position, velocity, ...): X/Y are the position. */
        rc = tr_projectile_new(sim, v2x, v2y, v4x, v4y, 818, proj->damage, 0.0f, proj->owner,
                               (0.0f - num4) * 4.0f, (float)(num6 * 4), 0.0f, &ps);
        if (rc != TR_TICK_OK)
            return rc;
        if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
        }
        v2x = v3x;
        v2y = v3y;
        num4 += (float)num6;
    }
    proj->position.x = v2x - (float)(proj->width / 2);
    proj->position.y = v2y - (float)(proj->height / 2);
    proj->ai[0] = 4.0f;
    proj->ai[1] = num4;
    proj->net_update = 1;
    *out = 1;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_067(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    tr_tick_vec2_t center;
    tr_tick_vec2_t pcenter;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t size;
    int32_t num;
    float num2;
    float num3;
    int32_t num8;
    int32_t num9;
    int32_t attack_target;
    int flag8;
    int flag9;
    int flag11;
    int rc;
    int32_t i;
    int pirate;
    int flinx;
    int tiger;
    int tiger4;
    int frog;
    int flag10;
    int32_t t;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 67 has no sim");
    if (!tr_projectile_style67_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 67 type=%d Projectile.cs 34997",
                                (int)proj->type);
    }
    pl = owner_player(sim, proj);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "unimplemented AI_067 owner=%d Projectile.cs 34999",
                                (int)proj->owner);
    if (!pl->active) {
        /* Projectile.cs 35000-35002. */
        proj->active = 0;
        return TR_TICK_OK;
    }

    t = proj->type;
    pirate = t == 393 || t == 394 || t == 395;
    flinx = t == 951; /* flag5 */
    tiger = t == 833 || t == 834 || t == 835; /* flag3 */
    tiger4 = t == 834 || t == 835; /* flag4 */
    frog = t == 758; /* flag2, Vampire Frog */
    num = 450;
    num2 = 500.0f;
    num3 = 300.0f;
    if (flinx) {
        /* Projectile.cs 35014-35021. */
        if (pl->dead)
            pl->flinx_minion = 0;
        if (pl->flinx_minion)
            proj->time_left = 2;
        num = 800;
    } else if (frog) {
        /* Projectile.cs 35087-35095. */
        if (pl->dead)
            pl->vampire_frog = 0;
        if (pl->vampire_frog)
            proj->time_left = 2;
        num = 800;
    } else if (tiger) {
        /* Projectile.cs 35034-35081. */
        if (pl->dead)
            pl->storm_tiger = 0;
        if (pl->storm_tiger)
            proj->time_left = 2;
        num = 800;
        if (proj->ai[0] != 4.0f && !(proj->velocity.x == 0.0f && proj->velocity.y == 0.0f)
            && tr_rng_next_max(&sim->main_rand, 18, 35043u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 269, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.005f,
                                              proj->velocity.y * 0.005f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->ai[0] != 4.0f) {
            /* Projectile.cs 35051-35058. 835: Color.Lerp(OurFavoriteColor
             * (255, 231, 69), White, 0.8) = (255, 250, 217), each channel
             * (int)MathHelper.Lerp. */
            rc = TR_TICK_OK;
            if (t == 833)
                rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.5f, 0.5f, 0.5f);
            if (t == 834)
                rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, 0.8f, 0.8f, 0.8f);
            if (t == 835)
                rc = tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, (float)(int32_t)(255.0f + (255.0f - 255.0f) * 0.8f) / 255.0f,
                    (float)(int32_t)(231.0f + (255.0f - 231.0f) * 0.8f) / 255.0f,
                    (float)(int32_t)(69.0f + (255.0f - 69.0f) * 0.8f) / 255.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (proj->owner == sim->world.my_player) {
            if (proj->local_ai[0] <= 0.0f) {
                int32_t num5 = t == 834 ? 300 : t == 835 ? 240 : 360;

                if (proj->damage != 0) {
                    int flag6 = 0;

                    rc = tiger_special_attack(sim, proj, pl, &flag6);
                    if (rc != TR_TICK_OK)
                        return rc;
                    proj->local_ai[0] = flag6 ? (float)num5 : 10.0f;
                }
            } else {
                proj->local_ai[0] -= 1.0f;
            }
        }
    } else if (pirate) {
        /* Projectile.cs 35005, 35024-35031. */
        if (pl->dead)
            pl->pirate_minion = 0;
        if (pl->pirate_minion)
            proj->time_left = 2;
        num = 800;
    } else {
        /* Light pets. Projectile.cs 35097-35122. */
        uint8_t *pf = t == 500 ? &pl->crimson_heart
            : t == 653 ? &pl->companion_cube : &pl->pet_flag_dirtiest_block;
        num2 = t == 653 ? 300.0f : 200.0f;
        if (pl->dead)
            *pf = 0;
        if (*pf)
            proj->time_left = 2;
    }
    if (tiger && proj->ai[0] == 4.0f) {
        /* Projectile.cs 35124-35137. */
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        proj->frame = tiger4 ? 11 : 9;
        proj->ai[1] -= 1.0f;
        if (!(proj->ai[1] <= 0.0f))
            return TR_TICK_OK;
        proj->ai[0] = 0.0f;
        proj->ai[1] = 0.0f;
        proj->net_update = 1;
    }
    num8 = 0;
    num9 = 15;
    attack_target = -1;
    /* flag8 is false for 500/653/1018. Projectile.cs 35241-35243. */
    flag8 = pirate || flinx || tiger || frog;
    flag9 = 1;

    pcenter = entity_center(pl->position, pl->width, pl->height);
    center = entity_center(proj->position, proj->width, proj->height);
    size.x = (float)proj->width;
    size.y = (float)proj->height;

    /* Projectile.cs 35139-35165. */
    vector = pcenter;
    if (flinx) {
        vector.x -= (float)((45 + pl->width / 2) * pl->direction);
        vector.x -= (float)(proj->minion_pos * 30 * pl->direction);
    } else if (pirate) {
        vector.x -= (float)((15 + pl->width / 2) * pl->direction);
        vector.x -= (float)(proj->minion_pos * 20 * pl->direction);
    } else if (tiger) {
        vector.x -= (float)((15 + pl->width / 2) * pl->direction);
        vector.x -= (float)(proj->minion_pos * 40 * pl->direction);
    } else if (frog) {
        vector.x -= (float)((35 + pl->width / 2) * pl->direction);
        vector.x -= (float)(proj->minion_pos * 40 * pl->direction);
    } else if (t == 500) {
        vector.x -= (float)((15 + pl->width / 2) * pl->direction);
        vector.x -= (float)(40 * pl->direction);
    }

    if (t == 500) {
        rc = heart_update(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 1018)
        proj->rotation += proj->velocity.x / 20.0f;
    if (t == 653) {
        rc = cube_update(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    center = entity_center(proj->position, proj->width, proj->height);

    /* Projectile.cs 35245-35274. */
    proj->should_fall_through =
        (pl->position.y + (float)pl->height - 12.0f
         > proj->position.y + (float)proj->height) ? 1 : 0;
    proj->friendly = 0;
    if (flinx) {
        /* Projectile.cs 35252-35255. */
        flag9 = 0;
        proj->friendly = 1;
    }
    if (frog) {
        /* Projectile.cs 35257-35261. */
        proj->friendly = 1;
        num9 = 20;
        num8 = 60;
    }
    flag10 = proj->ai[0] == 5.0f;
    if (tiger) {
        /* Projectile.cs 35263-35267. */
        flag9 = 0;
        proj->friendly = 1;
        proj->original_damage = pl->highest_storm_tiger_gem_original_damage;
    }
    flag11 = proj->ai[0] == 0.0f;
    if (tiger && flag10)
        flag11 = 1;
    if (flag11 && flag8) {
        rc = minion_find_target(sim, proj, pl, num, &attack_target);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (tiger && flag10)
        return tiger_ai5(sim, proj, attack_target, num, tiger4);
    if (proj->ai[0] == 5.0f)
        return fail_line(sim, 35270);

    /* Return-to-owner flight. Projectile.cs 35341-35441. */
    if (proj->ai[0] == 1.0f) {
        float num17 = 0.2f;
        float num18 = 10.0f;
        int32_t num19 = 200;
        tr_tick_vec2_t vector6;
        float num20;
        float pabs;

        proj->tile_collide = 0;
        pabs = fabsf(pl->velocity.x) + fabsf(pl->velocity.y);
        if (num18 < pabs)
            num18 = pabs;
        vector6.x = pcenter.x - center.x;
        vector6.y = pcenter.y - center.y;
        num20 = vec_len(vector6);
        if (num20 > 2000.0f) {
            proj->position.x = pcenter.x - size.x / 2.0f;
            proj->position.y = pcenter.y - size.y / 2.0f;
            center = entity_center(proj->position, proj->width, proj->height);
        }
        if (num20 < (float)num19 && pl->velocity.y == 0.0f
            && proj->position.y + (float)proj->height
               <= pl->position.y + (float)pl->height
            && !solid_collision(sim, proj->position, proj->width, proj->height)) {
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
            if (proj->velocity.y < -6.0f)
                proj->velocity.y = -6.0f;
        }
        if (!(num20 < 60.0f)) {
            vector6 = vec_normalize(vector6);
            vector6.x *= num18;
            vector6.y *= num18;
            if (proj->velocity.x < vector6.x) {
                proj->velocity.x += num17;
                if (proj->velocity.x < 0.0f)
                    proj->velocity.x += num17 * 1.5f;
            }
            if (proj->velocity.x > vector6.x) {
                proj->velocity.x -= num17;
                if (proj->velocity.x > 0.0f)
                    proj->velocity.x -= num17 * 1.5f;
            }
            if (proj->velocity.y < vector6.y) {
                proj->velocity.y += num17;
                if (proj->velocity.y < 0.0f)
                    proj->velocity.y += num17 * 1.5f;
            }
            if (proj->velocity.y > vector6.y) {
                proj->velocity.y -= num17;
                if (proj->velocity.y > 0.0f)
                    proj->velocity.y -= num17 * 1.5f;
            }
        }
        if (proj->velocity.x != 0.0f)
            proj->sprite_direction = fsign(proj->velocity.x);
        if (flinx) {
            /* Projectile.cs 35392-35402. */
            proj->frame_counter++;
            if (proj->frame_counter > 3) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 2 || proj->frame >= tr_proj_sets_main_proj_frames(t))
                proj->frame = 2;
            proj->rotation = angle_towards(proj->rotation,
                                           proj->rotation + 0.25f * (float)proj->sprite_direction,
                                           0.25f);
        }
        if (frog) {
            /* Projectile.cs 35418-35425. */
            int32_t num21 = 3;

            if (++proj->frame_counter >= num21 * 4)
                proj->frame_counter = 0;
            proj->frame = 14 + proj->frame_counter / num21;
            proj->rotation = proj->velocity.x * 0.15f;
        }
        if (tiger) {
            /* Projectile.cs 35427-35433. */
            proj->frame = tiger4 ? 10 : 8;
            proj->rotation += 0.6f * (float)proj->sprite_direction;
        }
        if (pirate) {
            /* Pirate frames. Projectile.cs 35405-35416. */
            proj->frame_counter++;
            if (proj->frame_counter > 3) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if ((proj->frame < 10) | (proj->frame > 13))
                proj->frame = 10;
            proj->rotation = proj->velocity.x * 0.1f;
        }
        if (t == 1018 && sim->world.my_player >= 0
            && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].misc_counter % 3 == 0) {
            /* Projectile.cs 35435-35439. */
            int32_t ds;
            tr_tick_vec2_t dv;
            rc = new_dust(sim, proj->position.x - 2.0f, proj->position.y - 2.0f, 20, 20, 0,
                          0.0f, 0.0f, 0.8f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            dv = rotated_by_random(sim, -proj->velocity.x * 0.25f, -proj->velocity.y * 0.25f,
                                   0.2617993950843811, 35439u);
            (void)tr_npc_dust_set_vec2(sim, ds, "velocity", dv.x, dv.y);
        }
    }

    if (proj->ai[0] == 2.0f && proj->ai[1] < 0.0f) {
        /* Projectile.cs 35443-35451. num9 is always >= 0 for pirates. */
        proj->friendly = 0;
        proj->ai[1] += 1.0f;
        if (num9 >= 0) {
            proj->ai[1] = 0.0f;
            proj->ai[0] = 0.0f;
            proj->net_update = 1;
            return TR_TICK_OK;
        }
    } else if (proj->ai[0] == 2.0f) {
        /* Projectile.cs 35453-35496. */
        proj->sprite_direction = proj->direction;
        proj->rotation = 0.0f;
        if (pirate) {
            proj->friendly = 1;
            proj->frame = 4 + (int)((float)num9 - proj->ai[1]) / (num9 / 3);
            if (proj->velocity.y != 0.0f)
                proj->frame += 3;
        }
        if (frog) {
            /* Projectile.cs 35463-35478. */
            float num23 = ((float)num9 - proj->ai[1]) / (float)num9;
            int32_t num24;

            if ((double)num23 > 0.25 && (double)num23 < 0.75)
                proj->friendly = 1;
            num24 = (int32_t)(num23 * 5.0f);
            if (num24 > 2)
                num24 = 4 - num24;
            if (proj->velocity.y != 0.0f)
                proj->frame = 21 + num24;
            else
                proj->frame = 18 + num24;
            if (proj->velocity.y == 0.0f)
                proj->velocity.x *= 0.8f;
        }
        proj->velocity.y += 0.4f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        proj->ai[1] -= 1.0f;
        if (proj->ai[1] <= 0.0f) {
            if (num8 <= 0) {
                proj->ai[1] = 0.0f;
                proj->ai[0] = 0.0f;
                proj->net_update = 1;
                return TR_TICK_OK;
            }
            proj->ai[1] = (float)(-num8);
        }
    }

    if (attack_target >= 0) {
        /* Projectile.cs 35498-35567. */
        float max_distance2 = (float)num;
        float num25 = 20.0f;
        const tr_tick_npc_t *npc2;

        if (frog)
            num25 = 50.0f; /* Projectile.cs 35501-35502 */
        tr_tick_vec2_t npc_center;
        float dummy_my;
        float dummy_pl;
        int dummy_closer;
        int in_range;

        if (attack_target >= sim->npc_count || attack_target >= TR_TICK_CS_MAX_NPCS)
            return fail_line(sim, 35504);
        npc2 = &sim->npcs[attack_target];
        npc_center = entity_center(npc2->position, npc2->width, npc2->height);
        vector = npc_center;
        in_range = is_in_range(sim, proj, pl, npc2, max_distance2,
                               &dummy_my, &dummy_pl, &dummy_closer);
        if (in_range < 0)
            return in_range;
        if (in_range) {
            int flag12;
            proj->should_fall_through =
                (npc_center.y > proj->position.y + (float)proj->height) ? 1 : 0;
            flag12 = proj->velocity.y == 0.0f;
            if (proj->wet && proj->velocity.y > 0.0f && !proj->should_fall_through)
                flag12 = 1;
            if (npc_center.y < center.y - 30.0f && flag12) {
                float num26 = (npc_center.y - center.y) * -1.0f;
                float num27 = 0.4f;
                float num28 = (float)sqrt((double)(num26 * 2.0f * num27));
                if (num28 > 26.0f)
                    num28 = 26.0f;
                proj->velocity.y = 0.0f - num28;
            }
            if (flag9 && vec_dist(center, vector) < num25) {
                float len = vec_len(proj->velocity);
                if (len > 10.0f) {
                    /* FNA Vector2 / float multiplies by 1 / divider. */
                    float inv_div = 1.0f / (len / 10.0f);
                    proj->velocity.x *= inv_div;
                    proj->velocity.y *= inv_div;
                }
                proj->ai[0] = 2.0f;
                proj->ai[1] = (float)num9;
                proj->net_update = 1;
                proj->direction = (npc_center.x - center.x > 0.0f) ? 1 : -1;
            }
            if (tiger) {
                /* Projectile.cs 35533-35558. */
                /* nPC2.Top.ToTileCoordinates(). */
                int32_t ptx = (int32_t)(npc_center.x / 16.0f);
                int32_t pty = (int32_t)(npc2->position.y / 16.0f);
                int32_t num29 = 0, num30 = pty;

                while (num29 < 15) {
                    if (!tile_in(&sim->ck->world, ptx, num30)
                        || tile_active(&sim->ck->world, ptx, num30))
                        break;
                    num29++;
                    num30++;
                }
                if (num29 >= 15) {
                    proj->ai[0] = 5.0f;
                    proj->ai[1] = 0.0f;
                    proj->net_update = 1;
                    return TR_TICK_OK;
                }
                if (hitbox_intersects(proj, npc2) && proj->velocity.y >= 0.0f) {
                    proj->velocity.y = -4.0f;
                    proj->velocity.x = (float)(proj->direction * 10);
                }
            }
            if (frog) {
                /* Projectile.cs 35560-35566. */
                int32_t num31 = 1;

                if (npc_center.x - center.x < 0.0f)
                    num31 = -1;
                vector.x += (float)(20 * -num31);
            }
        }
    }

    if (proj->ai[0] == 0.0f && attack_target < 0) {
        /* Projectile.cs 35569-35588. */
        tr_tick_vec2_t vector7;
        float len;
        if (pl->rocket_delay2 > 0) {
            proj->ai[0] = 1.0f;
            proj->net_update = 1;
        }
        vector7.x = pcenter.x - center.x;
        vector7.y = pcenter.y - center.y;
        len = vec_len(vector7);
        if (len > 2000.0f) {
            proj->position.x = pcenter.x - size.x / 2.0f;
            proj->position.y = pcenter.y - size.y / 2.0f;
            center = entity_center(proj->position, proj->width, proj->height);
        } else if (len > num2 || fabsf(vector7.y) > num3) {
            proj->ai[0] = 1.0f;
            proj->net_update = 1;
            if (proj->velocity.y > 0.0f && vector7.y < 0.0f)
                proj->velocity.y = 0.0f;
            if (proj->velocity.y < 0.0f && vector7.y > 0.0f)
                proj->velocity.y = 0.0f;
        }
    }

    if (proj->ai[0] == 0.0f) {
        float num34 = 0.5f;
        float num35 = 4.0f;
        float num36 = 4.0f;
        float num37 = 0.1f;
        int32_t num39 = 0;
        int flag13 = 0;
        float num40;
        tr_tick_vec2_t vector13;
        int flag15;
        float num43;
        float pabs;
        int rc2;

        if (attack_target < 0) {
            /* Projectile.cs 35591-35626. */
            tr_tick_rect_t r;
            tr_tick_vec2_t tl;
            tr_tick_vec2_t origin;
            tr_tick_vec2_t vel;
            tr_tick_vec2_t clipped;
            if (vec_dist(center, pcenter) > 60.0f
                && vec_dist(center, vector) > 60.0f
                && fsign(vector.x - pcenter.x) != fsign(center.x - pcenter.x))
                vector = pcenter;
            r.w = tr_f32_to_i32(size.x);
            r.h = tr_f32_to_i32(size.y);
            r.x = tr_f32_to_i32(vector.x - size.x / 2.0f);
            r.y = tr_f32_to_i32(vector.y - size.y / 2.0f);
            for (i = 0; i < 20; i++) {
                tl.x = (float)r.x;
                tl.y = (float)r.y;
                if (solid_collision(sim, tl, r.w, r.h))
                    break;
                r.y += 16;
                vector.y += 16.0f;
            }
            origin.x = pcenter.x - size.x / 2.0f;
            origin.y = pcenter.y - size.y / 2.0f;
            vel.x = vector.x - pcenter.x;
            vel.y = vector.y - pcenter.y;
            clipped = tile_collision(sim, origin, vel, proj->width, proj->height);
            vector.x = origin.x + clipped.x;
            vector.y = origin.y + clipped.y;
            if (vec_dist(center, vector) < 32.0f) {
                float num32 = vec_dist(pcenter, vector);
                if (vec_dist(pcenter, center) < num32)
                    vector = center;
            }
            {
                tr_tick_vec2_t vector9;
                vector9.x = pcenter.x - vector.x;
                vector9.y = pcenter.y - vector.y;
                if (vec_len(vector9) > num2 || fabsf(vector9.y) > num3) {
                    tr_tick_rect_t r2;
                    tr_tick_vec2_t vector10;
                    tr_tick_vec2_t vector11;
                    float num33;
                    r2.w = tr_f32_to_i32(size.x);
                    r2.h = tr_f32_to_i32(size.y);
                    r2.x = tr_f32_to_i32(pcenter.x - size.x / 2.0f);
                    r2.y = tr_f32_to_i32(pcenter.y - size.y / 2.0f);
                    vector10.x = vector.x - pcenter.x;
                    vector10.y = vector.y - pcenter.y;
                    vector11.x = (float)r2.x;
                    vector11.y = (float)r2.y;
                    for (num33 = 0.0f; num33 < 1.0f; num33 += 0.05f) {
                        tr_tick_vec2_t vector12;
                        tr_tick_vec2_t probe;
                        vector12.x = (float)r2.x + vector10.x * num33;
                        vector12.y = (float)r2.y + vector10.y * num33;
                        probe.x = (float)r2.x + vector10.x * num33;
                        probe.y = (float)r2.y + vector10.y * num33;
                        if (solid_collision(sim, probe, r.w, r.h))
                            break;
                        vector11 = vector12;
                    }
                    vector.x = vector11.x + size.x / 2.0f;
                    vector.y = vector11.y + size.y / 2.0f;
                }
            }
        }

        proj->tile_collide = 1;
        if (flinx && attack_target != -1) {
            /* Projectile.cs 35634-35638. */
            num34 = 0.65f;
            num35 = 5.5f;
            num36 = 5.5f;
        }
        if (frog && attack_target != -1) {
            /* Projectile.cs 35646-35650. */
            num34 = 0.7f;
            num35 = 6.0f;
            num36 = 6.0f;
        }
        if (tiger && attack_target != -1) {
            /* Projectile.cs 35652-35656. */
            num34 = 1.0f;
            num35 = 8.0f;
            num36 = 8.0f;
        }
        if (pirate && attack_target != -1) {
            /* Projectile.cs 35640-35644. */
            num34 = 1.0f;
            num35 = 8.0f;
            num36 = 8.0f;
        }
        pabs = fabsf(pl->velocity.x) + fabsf(pl->velocity.y);
        if (num36 < pabs) {
            num36 = pabs;
            num34 = 0.7f;
        }
        if (t == 653 || t == 1018) {
            /* Projectile.cs 35663-35670. */
            float num38 = vec_len(pl->velocity);
            if (num38 < 0.1f)
                num38 = 0.0f;
            if (num38 != 0.0f && num38 < num36)
                num36 = num38;
        }

        num40 = vector.x - center.x;
        vector13.x = vector.x - center.x;
        vector13.y = vector.y - center.y;
        if ((t == 1018 && fabsf(num40) < 50.0f) || (t == 653 && fabsf(num40) < 150.0f)) {
            /* Projectile.cs 35676-35687. */
            proj->rotation = angle_towards(proj->rotation, 0.0f, 0.2f);
            proj->velocity.x *= 0.9f;
            if ((double)fabsf(proj->velocity.x) < 0.1)
                proj->velocity.x = 0.0f;
        } else if (fabsf(num40) > 5.0f) {
            if (num40 < 0.0f) {
                num39 = -1;
                if (proj->velocity.x > 0.0f - num35)
                    proj->velocity.x -= num34;
                else
                    proj->velocity.x -= num37;
            } else {
                num39 = 1;
                if (proj->velocity.x < num35)
                    proj->velocity.x += num34;
                else
                    proj->velocity.x += num37;
            }
            /* flag14 is true for 500, the Vampire Frog with a target, a high
             * Storm Tiger target and a touching Flinx. Projectile.cs 35702-35725. */
            if (t == 500 || (frog && attack_target != -1))
                flag13 = 1;
            if (tiger && vector13.y < -80.0f) /* Projectile.cs 35717. */
                flag13 = 1;
            if (flinx && attack_target > -1) {
                const tr_tick_npc_t *tn = &sim->npcs[attack_target];
                if (tr_f32_to_i32(tn->position.x) < tr_f32_to_i32(proj->position.x) + proj->width
                    && tr_f32_to_i32(proj->position.x) < tr_f32_to_i32(tn->position.x) + tn->width
                    && tr_f32_to_i32(tn->position.y) < tr_f32_to_i32(proj->position.y) + proj->height
                    && tr_f32_to_i32(proj->position.y) < tr_f32_to_i32(tn->position.y) + tn->height)
                    flag13 = 1;
            }
        } else {
            proj->velocity.x *= 0.9f;
            if (fabsf(proj->velocity.x) < num34 * 2.0f)
                proj->velocity.x = 0.0f;
        }

        flag15 = fabsf(vector13.x) >= 64.0f
            || (vector13.y <= -48.0f && fabsf(vector13.x) >= 8.0f);
        if (num39 != 0 && flag15) {
            int32_t num41 = tr_f32_to_i32(proj->position.x
                                          + (float)(proj->width / 2)) / 16;
            int32_t num42 = tr_f32_to_i32(proj->position.y) / 16;
            int32_t j;
            num41 += num39;
            num41 += tr_f32_to_i32(proj->velocity.x);
            for (j = num42; j < num42 + proj->height / 16 + 1; j++) {
                if (wg_solid_tile(sim, num41, j))
                    flag13 = 1;
            }
        }

        /* Projectile.cs 35744-35751. */
        if (t == 500 && proj->velocity.x != 0.0f)
            flag13 = 1;
        if ((t == 653 || t == 1018) && fabsf(proj->velocity.x) > 3.0f)
            flag13 = 1;

        rc2 = collision_step_up(sim, proj);
        if (rc2 != TR_TICK_OK)
            return rc2;
        center = entity_center(proj->position, proj->width, proj->height);
        num43 = get_lerp_value(0.0f, 100.0f, vector13.y, 1)
            * get_lerp_value(-2.0f, -6.0f, proj->velocity.y, 1);
        if (proj->velocity.y == 0.0f) {
            if (flag13) {
                rc2 = jump_over_tiles(sim, proj, num39);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (vector.y - center.y < -48.0f) {
                    float num46 = vector.y - center.y;
                    num46 *= -1.0f;
                    if (num46 < 60.0f)
                        proj->velocity.y = -6.0f;
                    else if (num46 < 80.0f)
                        proj->velocity.y = -7.0f;
                    else if (num46 < 100.0f)
                        proj->velocity.y = -8.0f;
                    else if (num46 < 120.0f)
                        proj->velocity.y = -9.0f;
                    else if (num46 < 140.0f)
                        proj->velocity.y = -10.0f;
                    else if (num46 < 160.0f)
                        proj->velocity.y = -11.0f;
                    else if (num46 < 190.0f)
                        proj->velocity.y = -12.0f;
                    else if (num46 < 210.0f)
                        proj->velocity.y = -13.0f;
                    else if (num46 < 270.0f)
                        proj->velocity.y = -14.0f;
                    else if (num46 < 310.0f)
                        proj->velocity.y = -15.0f;
                    else
                        proj->velocity.y = -16.0f;
                }
                if (proj->wet && num43 == 0.0f)
                    proj->velocity.y *= 2.0f;
            }
            if (t == 1018 && proj->local_ai[2] == 0.0f) {
                /* Projectile.cs 35821-35829. */
                int32_t l;
                proj->local_ai[2] = 1.0f;
                for (l = 0; l < 6; l++) {
                    int32_t ds;
                    tr_tick_vec2_t dv;
                    rc2 = new_dust(sim, proj->position.x + proj->velocity.x,
                                   proj->position.y + proj->velocity.y, 16, 16, 0,
                                   0.0f, 0.0f, 0.8f, &ds);
                    if (rc2 != TR_TICK_OK)
                        return rc2;
                    dv.x = proj->velocity.x * 0.25f;
                    dv.y = -2.0f + fabsf(proj->velocity.y) * 0.25f;
                    dv = rotated_by_random(sim, dv.x, dv.y, 0.2617993950843811, 35828u);
                    (void)tr_npc_dust_set_vec2(sim, ds, "velocity", dv.x, dv.y);
                }
            }
        } else if (t == 1018) {
            proj->local_ai[2] = 0.0f;
        }

        if (proj->velocity.x > num36)
            proj->velocity.x = num36;
        if (proj->velocity.x < 0.0f - num36)
            proj->velocity.x = 0.0f - num36;
        if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        if (proj->velocity.x > 0.0f)
            proj->direction = 1;
        if (proj->velocity.x == 0.0f)
            proj->direction = (pcenter.x > center.x) ? 1 : -1;
        if (proj->velocity.x > num34 && num39 == 1)
            proj->direction = 1;
        if (proj->velocity.x < 0.0f - num34 && num39 == -1)
            proj->direction = -1;
        proj->sprite_direction = proj->direction;

        if (flinx) {
            /* Projectile.cs 35857-35887. */
            if (proj->velocity.y == 0.0f) {
                proj->rotation = angle_towards(proj->rotation, 0.0f, 0.3f);
                if (proj->velocity.x == 0.0f) {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                } else if (fabsf(proj->velocity.x) >= 0.5f) {
                    proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                    proj->frame_counter++;
                    if (proj->frame_counter > 10) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                    if (proj->frame < 2 || proj->frame >= tr_proj_sets_main_proj_frames(t))
                        proj->frame = 2;
                } else {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                }
            } else {
                proj->rotation = fminf(4.0f, proj->velocity.y) * -0.1f;
                if (proj->sprite_direction == -1)
                    proj->rotation -= 6.2831855f;
                proj->frame_counter = 0;
                proj->frame = 1;
            }
        }

        if (frog) {
            /* Projectile.cs 35919-35976. */
            proj->rotation = 0.0f;
            if (proj->velocity.y == 0.0f) {
                if (proj->velocity.x == 0.0f) {
                    int32_t num47 = 4, num48;

                    if (++proj->frame_counter >= 7 * num47
                        && tr_rng_next_max(&sim->main_rand, 50, 35924u) == 0)
                        proj->frame_counter = 0;
                    num48 = proj->frame_counter / num47;
                    if (num48 >= 4)
                        num48 = 6 - num48;
                    if (num48 < 0)
                        num48 = 0;
                    proj->frame = 1 + num48;
                } else if (fabsf(proj->velocity.x) >= 0.5f) {
                    int32_t num49 = 15, num50 = 8;

                    proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                    proj->frame_counter++;
                    if (proj->frame_counter >= num50 * num49)
                        proj->frame_counter = 0;
                    proj->frame = proj->frame_counter / num49 + 5;
                } else {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                }
            } else if (proj->velocity.y != 0.0f) {
                if (proj->velocity.y < 0.0f) {
                    if (proj->frame > 9 || proj->frame < 5) {
                        proj->frame = 5;
                        proj->frame_counter = 0;
                    }
                    if (++proj->frame_counter >= 1 && proj->frame < 9) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                } else {
                    if (proj->frame > 13 || proj->frame < 9) {
                        proj->frame = 9;
                        proj->frame_counter = 0;
                    }
                    if (++proj->frame_counter >= 2 && proj->frame < 11) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                }
            }
        }

        if (tiger) {
            /* Projectile.cs 35978-36012. */
            int32_t num52 = tiger4 ? 10 : 8;

            proj->rotation = 0.0f;
            if (proj->velocity.y == 0.0f) {
                if (proj->velocity.x == 0.0f) {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                } else if (fabsf(proj->velocity.x) >= 0.5f) {
                    proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                    proj->frame_counter++;
                    if (proj->frame_counter > 10) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                    if (proj->frame >= num52 || proj->frame < 2)
                        proj->frame = 2;
                } else {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                }
            } else {
                proj->frame_counter = 0;
                proj->frame = tiger4 ? 9 : 1;
            }
        }

        /* Pirate frames. Projectile.cs 35890-35917. */
        if (pirate)
            proj->rotation = 0.0f;
        if (pirate && proj->velocity.y == 0.0f) {
            if (proj->velocity.x == 0.0f) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if (fabsf(proj->velocity.x) >= 0.5f) {
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
                if (proj->frame_counter > 10) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 4)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (pirate && proj->velocity.y != 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 14;
        }

        proj->velocity.y += 0.4f + num43 * 1.0f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
    }

    if (!pirate)
        return TR_TICK_OK;
    /* Pirate puff. Projectile.cs 36018-36037. */
    proj->local_ai[0] += 1.0f;
    if (proj->velocity.x == 0.0f)
        proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] >= (float)tr_rng_next_range(&sim->main_rand, 900, 1200,
                                                      36025u)) {
        return fail_line(sim, 36025);
    }
    return TR_TICK_OK;
}
