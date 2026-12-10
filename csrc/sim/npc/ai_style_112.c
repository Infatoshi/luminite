/* Exact port of NPC.AI_112_FairyCritter.
 * Oracle: NPC.cs 32004-32006 / 35917-36383. Census ai_styles.json style=112.
 * Types 583, 584, 585. Fixtures cover idle hover (ai[2]==0), flee
 * (ai[2]==1) and the released fairy's lead to treasure (ai[2] 2-5,
 * fk-fairy-lead). */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/collision_tile.h"
#include "terraria/tables/tile_sets.h"

#include <math.h>
#include <string.h>

static const int32_t k_style112_types[] = {
    583, 584, 585
};

int tr_npc_style112_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style112_types) / sizeof(k_style112_types[0]); i++) {
        if (k_style112_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int math_sign_f32(float x)
{
    /* System.Math.Sign(float). */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static float math_helper_lerp(float a, float b, float t)
{
    /* Microsoft.Xna.Framework.MathHelper.Lerp. */
    return a + (b - a) * t;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}




static int case0_hover(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float dx;
    float dy;
    float sx;
    float sy;
    int32_t ti;

    /* NPC.cs 35936-35971. */
    npc->lava_immune = 0;
    npc->no_tile_collide = 0;
    if (npc->ai[0] == 0.0f && npc->ai[1] == 0.0f) {
        npc->ai[0] = npc_center_x(npc);
        npc->ai[1] = npc_center_y(npc);
    }

    if (npc->local_ai[0] == 0.0f) {
        /* NextFloat, Next(2), NextFloat, Next(2). NPC.cs 35946. */
        /* One draw per statement: C leaves operand order unspecified. */
        sx = math_helper_lerp(2.0f, 4.0f, rng_next_float(sim, 35946u));
        sx *= (float)(tr_rng_next_max(&sim->main_rand, 2, 35946u) * 2 - 1);
        sy = math_helper_lerp(1.0f, 2.0f, rng_next_float(sim, 35946u));
        sy *= (float)(tr_rng_next_max(&sim->main_rand, 2, 35946u) * 2 - 1);
        npc->velocity.x = sx * 0.7f;
        npc->velocity.y = sy * 0.7f;
        npc->local_ai[0] = 1.0f;
        npc->net_update = 1;
    }

    dx = npc->ai[0] - npc_center_x(npc);
    dy = npc->ai[1] - npc_center_y(npc);
    if (vec2_len(dx, dy) > 20.0f) {
        float vx = (dx > 0.0f) ? 1.0f : -1.0f;
        float vy = (dy > 0.0f) ? 1.0f : -1.0f;
        npc->velocity.x += vx * 0.04f;
        npc->velocity.y += vy * 0.04f;
        if (fabsf(npc->velocity.y) > 2.0f)
            npc->velocity.y *= 0.95f;
    }

    {
        int rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 target NPC.cs 35960");
    if (!pl->dead
        && vec2_dist(player_center_x(pl), player_center_y(pl),
                     npc_center_x(npc), npc_center_y(npc)) < 250.0f) {
        npc->ai[2] = 1.0f;
        npc->direction = (player_center_x(pl) > npc_center_x(npc)) ? -1 : 1;
        if (npc->velocity.x * (float)npc->direction < 0.0f)
            npc->velocity.x = (float)npc->direction * 2.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int case1_flee(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num12 = 4.5f;
    int32_t num13;
    int32_t num14 = 20;
    int32_t num15;
    int32_t num16 = 8;
    int flag5 = 1;
    int flag6 = 0;
    int32_t i;
    const tr_world_t *w;

    /* NPC.cs 35973-36036. */
    npc->lava_immune = 0;
    npc->no_tile_collide = 0;
    if (npc->collide_x) {
        npc->direction *= -1;
        npc->velocity.x = (float)npc->direction * 2.0f;
    }
    if (npc->collide_y)
        npc->velocity.y = (npc->old_velocity.y > 0.0f) ? 1.0f : -1.0f;

    if (math_sign_f32(npc->velocity.x) != npc->direction
        || fabsf(npc->velocity.x) < num12) {
        npc->velocity.x += (float)npc->direction * 0.04f;
        if (npc->velocity.x * (float)npc->direction < 0.0f) {
            if (fabsf(npc->velocity.x) > num12)
                npc->velocity.x += (float)npc->direction * 0.4f;
            else
                npc->velocity.x += (float)npc->direction * 0.2f;
        } else if (fabsf(npc->velocity.x) > num12) {
            npc->velocity.x = (float)npc->direction * num12;
        }
    }

    num13 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
    if (npc->direction < 0)
        num13 -= num14;
    num15 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    w = &sim->ck->world;
    for (i = num13; i <= num13 + num14; i++) {
        int32_t j;
        for (j = num15; j < num15 + num16; j++) {
            int sol = 0;
            if (!tile_in(w, i, j))
                continue;
            if (tile_nactive(w, i, j)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, i, j));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 36012");
            }
            if (sol || tile_liquid(w, i, j) > 0) {
                if (j < num15 + 5)
                    flag6 = 1;
                flag5 = 0;
                break;
            }
        }
    }

    if (flag5)
        npc->velocity.y += 0.05f;
    else
        npc->velocity.y -= 0.2f;
    if (flag6)
        npc->velocity.y -= 0.3f;
    if (npc->velocity.y > 3.0f)
        npc->velocity.y = 3.0f;
    if (npc->velocity.y < -5.0f)
        npc->velocity.y = -5.0f;
    return TR_TICK_OK;
}


/* Lead-to-treasure modes (ai[2] 2-7). NPC.cs 36038-36330 (critters lane). */

static const float k_pi = (float)3.141592653589793;

static void vec2_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize. */
    float num = 1.0f / (float)sqrt((double)((*x * *x) + (*y * *y)));
    *x *= num;
    *y *= num;
}

typedef struct {
    int32_t x, y, w, h;
} rect_t;

static rect_t centered_rect(float cx, float cy, float sw, float sh)
{
    /* Utils.CenteredRectangle. Utils.cs 559. */
    rect_t r;
    r.x = (int32_t)(cx - sw / 2.0f);
    r.y = (int32_t)(cy - sh / 2.0f);
    r.w = (int32_t)sw;
    r.h = (int32_t)sh;
    return r;
}

static int rect_intersects(rect_t a, rect_t b)
{
    /* Rectangle.Intersects. */
    return b.x < a.x + a.w && a.x < b.x + b.w && b.y < a.y + a.h && a.y < b.y + b.h;
}

static rect_t npc_hitbox(const tr_tick_npc_t *npc)
{
    rect_t r;
    r.x = (int32_t)npc->position.x;
    r.y = (int32_t)npc->position.y;
    r.w = npc->width;
    r.h = npc->height;
    return r;
}

static void closest_point_in_rect(rect_t r, float px, float py, float *ox, float *oy)
{
    /* Utils.ClosestPointInRect. Utils.cs 901-916. */
    *ox = px;
    *oy = py;
    if (*ox < (float)r.x)
        *ox = (float)r.x;
    if (*ox > (float)(r.x + r.w))
        *ox = (float)(r.x + r.w);
    if (*oy < (float)r.y)
        *oy = (float)r.y;
    if (*oy > (float)(r.y + r.h))
        *oy = (float)(r.y + r.h);
}

static int target_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, tr_tick_player_t **out,
                         int32_t line)
{
    /* GetTargetData with a player target (NPC.cs 983-992). A dead target
     * fails HasValidTarget and hands back a default (None) target at (0, 0),
     * so the flag3/flag4 "dead player" arms cannot fire; that default target
     * stays fail-closed. */
    tr_tick_player_t *pl = player_at(sim, npc->target);
    *out = pl;
    if (!pl || npc->target >= 255 || !pl->active || pl->dead || pl->ghost)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 GetTargetData without a live player NPC.cs %d",
                                (int)line);
    return TR_TICK_OK;
}

static float aimed_center_x(const tr_tick_player_t *pl)
{
    /* NPCAimedTarget.Center: Position + Size / 2f. */
    return pl->position.x + (float)pl->width / 2.0f;
}

static float aimed_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)pl->height / 2.0f;
}

static int wg_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(int, int). WorldGen.cs 51917-51934. */
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    uint16_t t;
    if (!tile_in(w, x, y))
        return 0;
    b = w->state[tid(w, x, y)].bits;
    t = w->tile_type[tid(w, x, y)];
    if ((int32_t)t >= 699)
        return 0;
    return (b & TR_STATE_ACTIVE) && sim->world.tile_solid[t] && !sim->world.tile_solid_top[t]
        && !(b & TR_STATE_HALF_BLOCK) && !(b & TR_STATE_SLOPE_MASK) && !(b & TR_STATE_ACTUATED);
}

static int in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_worldgen_in_world(x, y, 0, sim->world.max_tiles_x, sim->world.max_tiles_y);
}

static int bird_flight(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t down_range,
                       int32_t up_range, int32_t tx, int32_t ty, int *go_down, int *go_up)
{
    /* NPC.GetBirdFlightRecommendation. NPC.cs 36414-36434. */
    const tr_world_t *w = &sim->ck->world;
    int32_t x = tx + npc->direction, i;
    *go_down = 1;
    *go_up = 0;
    for (i = ty; i < ty + down_range && in_world(sim, x, i); i++) {
        int sol = 0;
        if (!tile_in(w, x, i))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_112 bird scan tile");
        if (tile_nactive(w, x, i)) {
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, x, i));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 36425");
        }
        if (sol || tile_liquid(w, x, i) > 0) {
            if (i < ty + up_range)
                *go_up = 1;
            *go_down = 0;
            break;
        }
    }
    return TR_TICK_OK;
}

static void fairy_circle_offset(const tr_tick_npc_t *npc, float elapsed, float rot, float height,
                                float *ox, float *oy)
{
    /* NPC.GetFairyCircleOffset. NPC.cs 36436. */
    float a = k_pi * 2.0f * elapsed + k_pi / 2.0f;
    float x = ((float)cos((double)a) + 0.0f) * (float)(6 * -npc->direction);
    float y = ((float)sin((double)a) + -1.0f) * height;
    float c = (float)cos((double)rot), sn = (float)sin((double)rot);
    *ox = 0.0f + (x * c - y * sn);
    *oy = 0.0f + (x * sn + y * c);
}

static int ore_finder_valid(const tr_world_t *w, int32_t x, int32_t y, uint16_t t)
{
    /* SceneMetrics.IsValidForOreFinder. SceneMetrics.cs 441-450. */
    int16_t fx = w->state[tid(w, x, y)].frame_x;
    if (t == 227 && (fx < 272 || fx > 374))
        return 0;
    if (t == 129 && fx < 324)
        return 0;
    return tr_tile_sets_main_tile_ore_finder_priority((int32_t)t) > 0;
}

static int fairy_lure_tile(uint16_t t)
{
    /* TileID.Sets.FriendlyFairyCanLureTo. TileID.cs 450. */
    static const uint16_t k[] = { 8, 169, 21, 467, 107, 108, 111, 221, 222, 223, 211, 12,
                                  665, 639, 236, 227 };
    size_t i;
    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (k[i] == t)
            return 1;
    return 0;
}

static int fairy_treasure(tr_tick_sim_t *sim, const tr_tick_npc_t *npc, int32_t *tx, int32_t *ty,
                          int *found)
{
    /* NPC.GetFairyTreasureCoords. NPC.cs 36438-36483. */
    const tr_world_t *w = &sim->ck->world;
    int32_t px = tr_f32_to_i32(npc_center_x(npc) / 16.0f), py = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    int32_t l = px - 75, t = py - 50, r = l + 151, b = t + 101;
    int32_t l2 = 40, t2 = 40, r2 = sim->world.max_tiles_x - 40, b2 = sim->world.max_tiles_y - 40;
    int32_t num2 = -1, i, j;
    float num3 = -1.0f;
    /* Rectangle.Intersect. */
    if (l < l2) l = l2;
    if (t < t2) t = t2;
    if (r > r2) r = r2;
    if (b > b2) b = b2;
    if (r < l || b < t) {
        l = t = 0;
        r = b = -1;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 empty treasure rect NPC.cs 36446");
    }
    *found = 0;
    for (i = l; i <= r; i++) {
        for (j = t; j <= b; j++) {
            uint16_t tt;
            int32_t num4;
            if (!tile_in(w, i, j))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_112 treasure scan tile");
            if (!(w->state[tid(w, i, j)].bits & TR_STATE_ACTIVE))
                continue;
            tt = w->tile_type[tid(w, i, j)];
            if (!fairy_lure_tile(tt) || !ore_finder_valid(w, i, j, tt))
                continue;
            num4 = tr_tile_sets_main_tile_ore_finder_priority((int32_t)tt);
            if (tr_tile_sets_ore((int32_t)tt)) {
                int32_t num8 = 0, k, m;
                for (k = i - 3; k <= i + 3; k++)
                    for (m = j - 3; m <= j + 3; m++)
                        if ((w->state[tid(w, k, m)].bits & TR_STATE_ACTIVE)
                            && w->tile_type[tid(w, k, m)] == tt)
                            num8++;
                if (num8 < 40)
                    num4 = -1;
            }
            if (num2 <= num4) {
                float num9 = vec2_dist(npc_center_x(npc), npc_center_y(npc),
                                       (float)(i * 16 + 8), (float)(j * 16 + 8));
                if (num2 != num4 || !(num9 >= num3)) {
                    num2 = num4;
                    num3 = num9;
                    *tx = i;
                    *ty = j;
                }
            }
        }
    }
    *found = num2 != -1;
    return TR_TICK_OK;
}

static int npc_solid_collision(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h,
                                  int *solid)
{
    /* Collision.SolidCollision(Position, Width, Height). */
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = x;
    pos.y = y;
    *solid = tr_collision_solid_collision(&ctx, pos, w, h) ? 1 : 0;
    return TR_TICK_OK;
}

static int case2_approach(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 36038-36106. */
    tr_tick_player_t *pl;
    rect_t r;
    float cx, cy, dx, dy, num8, vx, vy;
    int32_t ptx, pty;
    int rc;
    npc->no_tile_collide = 1;
    rc = target_player(sim, npc, &pl, 36040);
    if (rc != TR_TICK_OK)
        return rc;
    r = centered_rect(aimed_center_x(pl), aimed_center_y(pl), (float)(pl->width + 60),
                      (float)(pl->height / 2));
    if (sim->world.net_mode != 1 && rect_intersects(npc_hitbox(npc), r)) {
        int32_t tx = 0, ty = 0;
        int found;
        rc = fairy_treasure(sim, npc, &tx, &ty, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->ai[0] = (float)tx;
            npc->ai[1] = (float)ty;
            npc->ai[2] = 3.0f;
        } else {
            npc->ai[2] = 6.0f;
        }
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    closest_point_in_rect(r, npc_center_x(npc), npc_center_y(npc), &cx, &cy);
    dx = cx - npc_center_x(npc);
    dy = cy - npc_center_y(npc);
    vec2_normalize(&dx, &dy);
    vx = dx * 2.0f;
    vy = dy * 2.0f;
    num8 = vec2_dist(npc_center_x(npc), npc_center_y(npc), cx, cy);
    if (num8 > 150.0f) {
        vx *= 2.0f;
        vy *= 2.0f;
    } else if (num8 > 80.0f) {
        vx *= 1.5f;
        vy *= 1.5f;
    }
    npc->velocity.x = npc->velocity.x + (vx - npc->velocity.x) * 0.07f;
    npc->velocity.y = npc->velocity.y + (vy - npc->velocity.y) * 0.07f;
    ptx = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
    pty = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    if (npc->ai[3] < 300.0f) {
        int gd, gu;
        rc = bird_flight(sim, npc, 6, 3, ptx, pty, &gd, &gu);
        if (rc != TR_TICK_OK)
            return rc;
        if (gd)
            npc->velocity.y += 0.05f;
        if (gu)
            npc->velocity.y -= 0.02f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    }
    if (in_world(sim, ptx, pty)) {
        if (wg_solid_tile(sim, ptx, pty))
            npc->ai[3] = fminf(npc->ai[3] + 2.0f, 400.0f);
        else
            npc->ai[3] = fmaxf(npc->ai[3] - 1.0f, 0.0f);
    }
    return TR_TICK_OK;
}

static int case3_circle(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* NPC.cs 36108-36145. PlaySound is presentation. */
    npc->no_tile_collide = 1;
    if (npc->ai[3] <= 15.0f) {
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
    } else {
        tr_tick_player_t *pl = player_at(sim, npc->target);
        float num6 = 0.0f, num7 = npc->ai[3] - 15.0f, h = 22.0f, ax, ay, bx, by;
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_112 circle target");
        npc->sprite_direction = player_center_x(pl) > npc_center_x(npc) ? -1 : 1;
        *flag = 1;
        if (num7 <= 65.0f) {
            num6 = k_pi / 8.0f;
            h = 14.0f;
        } else if (num7 <= 130.0f) {
            num6 = -k_pi / 8.0f;
            h = 18.0f;
        }
        num6 *= (float)npc->direction;
        fairy_circle_offset(npc, num7 / 65.0f, num6, h, &ax, &ay);
        fairy_circle_offset(npc, num7 / 65.0f + 1.0f / 65.0f, num6, h, &bx, &by);
        npc->velocity.x = bx - ax;
        npc->velocity.y = by - ay;
    }
    npc->ai[3] += 1.0f;
    if (npc->ai[3] >= 210.0f) {
        int rc;
        npc->ai[2] = 4.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int case6_wait(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 36147-36182. */
    tr_tick_player_t *pl = player_at(sim, npc->target);
    float vx, vy;
    int rc;
    npc->no_tile_collide = 1;
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_112 wait target");
    vx = player_center_x(pl) - npc_center_x(npc);
    vy = player_center_y(pl) - npc_center_y(npc);
    if (vec2_len(vx, vy) > 100.0f) {
        npc->ai[2] = 2.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    {
        int solid = 0;
        rc = npc_solid_collision(sim, npc->position.x, npc->position.y, npc->width,
                                    npc->height, &solid);
        if (rc != TR_TICK_OK)
            return rc;
        if (!solid) {
            npc->no_tile_collide = 0;
            if (npc->collide_x)
                npc->velocity.x *= -1.0f;
            if (npc->collide_y)
                npc->velocity.y *= -1.0f;
        }
    }
    if (vec2_len(vx, vy) > 20.0f) {
        npc->velocity.x += (vx > 0.0f ? 1.0f : -1.0f) * 0.04f;
        npc->velocity.y += (vy > 0.0f ? 1.0f : -1.0f) * 0.04f;
        if (fabsf(npc->velocity.y) > 2.0f)
            npc->velocity.y *= 0.95f;
    }
    if (sim->world.net_mode != 1) {
        int32_t tx = 0, ty = 0;
        int found;
        rc = fairy_treasure(sim, npc, &tx, &ty, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->ai[0] = (float)tx;
            npc->ai[1] = (float)ty;
            npc->ai[2] = 3.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int case4_lead(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* NPC.cs 36184-36279. PlaySound is presentation; its Next(30) is not. */
    tr_tick_player_t *pl;
    rect_t r2;
    float num9, num10 = 300.0f, cx, cy, dx, dy, num11;
    int32_t ptx, pty;
    int rc;
    npc->no_tile_collide = 1;
    rc = target_player(sim, npc, &pl, 36186);
    if (rc != TR_TICK_OK)
        return rc;
    r2 = centered_rect(npc->ai[0] * 16.0f + 8.0f, npc->ai[1] * 16.0f + 8.0f, 5.0f, 5.0f);
    if (rect_intersects(npc_hitbox(npc), r2)) {
        npc->ai[2] = 5.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    num9 = vec2_dist(npc_center_x(npc), npc_center_y(npc), aimed_center_x(pl), aimed_center_y(pl));
    if (num9 > num10) {
        float fx, fy, len;
        if (num9 < num10 + 100.0f) {
            int solid = 0;
            rc = npc_solid_collision(sim, npc->position.x, npc->position.y, npc->width,
                                        npc->height, &solid);
            if (rc != TR_TICK_OK)
                return rc;
            if (!solid) {
                npc->no_tile_collide = 0;
                if (npc->collide_x)
                    npc->velocity.x *= -1.0f;
                if (npc->collide_y)
                    npc->velocity.y *= -1.0f;
            }
        }
        *flag = 1;
        npc->sprite_direction = player_center_x(pl) > npc_center_x(npc) ? -1 : 1;
        /* DirectionFrom(target center). */
        fx = npc_center_x(npc) - aimed_center_x(pl);
        fy = npc_center_y(npc) - aimed_center_y(pl);
        vec2_normalize(&fx, &fy);
        if (num9 > num10 + 60.0f) {
            npc->velocity.x += fx * -0.1f;
            npc->velocity.y += fy * -0.1f;
            (void)tr_rng_next_max(&sim->main_rand, 30, 36229u);
        } else if (num9 < num10 + 30.0f) {
            closest_point_in_rect(r2, npc_center_x(npc), npc_center_y(npc), &cx, &cy);
            dx = cx - npc_center_x(npc);
            dy = cy - npc_center_y(npc);
            vec2_normalize(&dx, &dy);
            npc->velocity.x += dx * 0.1f;
            npc->velocity.y += dy * 0.1f;
        }
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        if (len > 1.0f) {
            float m = 1.0f / vec2_len(npc->velocity.x, npc->velocity.y);
            npc->velocity.x *= m;
            npc->velocity.y *= m;
        }
        return TR_TICK_OK;
    }
    closest_point_in_rect(r2, npc_center_x(npc), npc_center_y(npc), &cx, &cy);
    dx = cx - npc_center_x(npc);
    dy = cy - npc_center_y(npc);
    vec2_normalize(&dx, &dy);
    num11 = vec2_dist(npc_center_x(npc), npc_center_y(npc), cx, cy);
    if (num11 > 150.0f) {
        dx *= 3.0f;
        dy *= 3.0f;
    } else if (num11 > 80.0f) {
        dx *= 2.0f;
        dy *= 2.0f;
    }
    ptx = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
    pty = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    npc->velocity.x = npc->velocity.x + (dx - npc->velocity.x) * 0.07f;
    npc->velocity.y = npc->velocity.y + (dy - npc->velocity.y) * 0.07f;
    if (npc->ai[3] < 300.0f) {
        int gd, gu;
        rc = bird_flight(sim, npc, 4, 2, ptx, pty, &gd, &gu);
        if (rc != TR_TICK_OK)
            return rc;
        if (gd)
            npc->velocity.y += 0.05f;
        if (gu)
            npc->velocity.y -= 0.05f;
        if (npc->velocity.y > 1.0f)
            npc->velocity.y = 1.0f;
        if (npc->velocity.y < -1.0f)
            npc->velocity.y = -1.0f;
    }
    if (wg_solid_tile(sim, ptx, pty))
        npc->ai[3] = fminf(npc->ai[3] + 2.0f, 400.0f);
    else
        npc->ai[3] = fmaxf(npc->ai[3] - 1.0f, 0.0f);
    return TR_TICK_OK;
}

static int fairy_effects(tr_tick_sim_t *sim, float px, float py, int32_t kind)
{
    /* NPC.FairyEffects. NPC.cs 36385-36412. PlaySound is presentation. */
    static const uint8_t pal[3][2][4] = {
        { { 255, 105, 180, 255 }, { 255, 182, 193, 255 } },
        { { 50, 205, 50, 255 }, { 32, 178, 170, 255 } },
        { { 65, 105, 225, 255 }, { 173, 216, 230, 255 } }
    };
    int32_t num = 4, i, pi = kind == 1 ? 1 : kind == 2 ? 2 : 0;
    for (i = 0; i < 40; i++) {
        float t = rng_next_float(sim, 36402u), m;
        uint8_t c[4];
        int32_t ds = 6000, k;
        int rc;
        for (k = 0; k < 4; k++) {
            float a = (float)pal[pi][0][k], b = (float)pal[pi][1][k];
            c[k] = (uint8_t)(int32_t)(a + (b - a) * t);
        }
        rc = tr_npc_dust_new(sim, px - (float)num * 0.5f, py - (float)num * 0.5f, num + 4, num + 4,
                             278, 0.0f, 0.0f, 200, c[0], c[1], c[2], c[3], 0.65f, &ds);
        m = 1.5f;
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
        if (rc == TR_TICK_OK && i >= 30)
            rc = tr_npc_dust_scale_velocity(sim, ds, 3.5f, 3.5f);
        else if (rc == TR_TICK_OK && i >= 20)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                     (float)tr_rng_next_range(&sim->main_rand, 0, 17, 36407u) * 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int case5_vanish(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *flag)
{
    /* NPC.cs 36281-36327. flag2 (tile gone) is never read. */
    npc->local_ai[1] = 0.0f;
    npc->no_tile_collide = 1;
    if (npc->ai[3] <= 15.0f) {
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
    } else {
        tr_tick_player_t *pl = player_at(sim, npc->target);
        float num3 = npc->ai[3] - 15.0f, num2, num4, ax, ay, bx, by;
        int32_t num5 = (int32_t)(num3 / 50.0f);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_112 vanish target");
        *flag = 1;
        num2 = (float)cos((double)((float)num5 * 1.0f)) * (k_pi * 2.0f) / 16.0f;
        num4 = (float)cos((double)((float)num5 * 2.0f)) * 10.0f + 8.0f;
        num2 *= (float)npc->direction;
        fairy_circle_offset(npc, num3 / 50.0f, num2, num4, &ax, &ay);
        fairy_circle_offset(npc, num3 / 50.0f + 0.02f, num2, num4, &bx, &by);
        npc->velocity.x = bx - ax;
        npc->velocity.y = by - ay;
        npc->sprite_direction = player_center_x(pl) > npc_center_x(npc) ? -1 : 1;
    }
    npc->ai[3] += 1.0f;
    if (sim->world.net_mode != 1 && npc->ai[3] > 200.0f) {
        npc->active = 0;
        if (sim->world.net_mode == 0) {
            int rc = fairy_effects(sim, npc_center_x(npc), npc_center_y(npc), npc->type - 583);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (sim->world.net_mode == 2) {
            npc->net_skip = -1;
            npc->life = 0;
        }
    }
    return TR_TICK_OK;
}

static int fairy_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num17 = 4;
    float dust_x;
    float dust_y;
    int rc;

    /* NPC.cs 36354-36377. Color picks are presentation. Lighting.AddLight
     * is presentation. NextFloat is an argument to NewDustDirect and always
     * runs when timeForVisualEffects is even. Dust.cs 145-165 culls the
     * spawn before further RNG. */
    if (tr_f64_to_i32(sim->world.time_for_visual_effects) % 2 != 0)
        return TR_TICK_OK;
    {
        /* Color.Lerp(value3, value4, NextFloat()). FNA Color.cs 1716. */
        static const uint8_t pal[3][2][4] = {
            { { 255, 105, 180, 255 }, { 255, 182, 193, 255 } }, /* HotPink, LightPink */
            { { 50, 205, 50, 255 }, { 32, 178, 170, 255 } },    /* LimeGreen, LightSeaGreen */
            { { 65, 105, 225, 255 }, { 173, 216, 230, 255 } }   /* RoyalBlue, LightBlue */
        };
        int pi = npc->type == 584 ? 1 : npc->type == 585 ? 2 : 0;
        float t = rng_next_float(sim, 36369u);
        uint8_t c[4];
        int32_t ds = 6000;
        int k;

        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        for (k = 0; k < 4; k++) {
            float a = (float)pal[pi][0][k], b = (float)pal[pi][1][k];

            c[k] = (uint8_t)(int32_t)(a + (b - a) * t);
        }
        dust_x = npc_center_x(npc) + npc->net_offset.x - (float)num17 * 0.5f;
        dust_y = npc_center_y(npc) + npc->net_offset.y - (float)num17 * 0.5f;
        rc = tr_npc_dust_new(sim, dust_x, dust_y, num17 + 4, num17 + 4, 278, 0.0f,
                             0.0f, 200, c[0], c[1], c[2], c[3], 0.65f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                          npc->velocity.y * 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        return rc;
    }
}

int tr_npc_ai_style_112(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t mode;
    int flag = 0;
    int32_t k;
    int32_t n;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_112 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_112 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style112_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=112 NPC.cs 35917",
                                (int)type);

    /* NPC.cs 35919-35933. */
    npc->lava_immune = 1;
    if (sim->world.net_mode != 1 && npc->ai[2] > 1.0f) {
        npc->local_ai[1] += 1.0f;
        if (npc->local_ai[1] >= 18000.0f) {
            npc->ai[2] = 7.0f;
            {
                tr_tick_player_t *pl = player_at(sim, npc->target);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_112 despawn target NPC.cs 35927");
                if (player_center_x(pl) < npc_center_x(npc))
                    npc->direction = 1;
                else
                    npc->direction = -1;
            }
            npc->net_update = 1;
        }
    }

    mode = tr_f32_to_i32(npc->ai[2]);
    switch (mode) {
    case 0:
        rc = case0_hover(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 1:
        rc = case1_flee(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 2:
        rc = case2_approach(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 3:
        rc = case3_circle(sim, npc, &flag);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 6:
        rc = case6_wait(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 4:
        rc = case4_lead(sim, npc, &flag);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 5:
        rc = case5_vanish(sim, npc, &flag);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 7:
        /* NPC.cs 36329-36335. EncourageDespawn(10), NPC.cs 1439-1445. */
        npc->no_tile_collide = 1;
        npc->velocity.x += 0.05f * (float)npc->direction;
        npc->velocity.x = fminf(fmaxf(npc->velocity.x, -10.0f), 10.0f);
        npc->velocity.y -= 0.025f;
        npc->velocity.y = fminf(fmaxf(npc->velocity.y, -5.0f), 5.0f);
        if (npc->time_left > 10)
            npc->time_left = 10;
        npc->despawn_encouraged = 1;
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 ai[2]=%d NPC.cs 35935",
                                (int)mode);
    }

    /* NPC.cs 36339. */
    npc->dont_take_damage = (npc->ai[2] > 1.0f) ? 1u : 0u;
    npc->dont_take_damage_from_hostiles = npc->dont_take_damage;

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < 200; k++) {
        tr_tick_npc_t *other;
        if (k == npc->who_am_i)
            continue;
        if (k >= n)
            continue;
        other = &sim->npcs[k];
        if (!other->active || other->ai_style != 112)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y)
            < (float)npc->width * 1.5f) {
            if (npc->position.y < other->position.y)
                npc->velocity.y -= 0.05f;
            else
                npc->velocity.y += 0.05f;
        }
    }

    if (!flag) {
        npc->direction = (npc->velocity.x >= 0.0f) ? 1 : -1;
        npc->sprite_direction = -npc->direction;
    }

    rc = fairy_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    {
        /* Lighting.AddLight(Center, value3.ToVector3() * 0.7): HotPink,
         * LimeGreen (584) or RoyalBlue (585). NPC.cs 36354-36377. */
        float lr = 255.0f, lg = 105.0f, lb = 180.0f;
        if (npc->type == 584) {
            lr = 50.0f;
            lg = 205.0f;
            lb = 50.0f;
        }
        if (npc->type == 585) {
            lr = 65.0f;
            lg = 105.0f;
            lb = 225.0f;
        }
        rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, lr / 255.0f * 0.7f, lg / 255.0f * 0.7f, lb / 255.0f * 0.7f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* AchievementsHelper.HandleSpecialEvent is presentation; on dedicated
     * server myPlayer != whoAmI so it returns. NPC.cs 36378-36381. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style112(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame fairy types 583-585. NPC.cs 53066-53076. */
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
    type = npc->type;
    if (!tr_npc_style112_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-112 type NPC.cs 53066");
    }
    npc->rotation = npc->velocity.x * 0.1f;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
