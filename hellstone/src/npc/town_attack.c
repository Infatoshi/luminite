/* Town NPC combat arms of NPC.AI_007_TownEntities.
 * Oracle: NPC.cs hostile search 40334-40433, attack states 41000-41783,
 * social/attack RNG 41847-42150. Unreached branches stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

static const int32_t town_attack_types[] = {
    17, 18, 19, 20, 22, 38, 54, 107, 108, 124, 142, 160, 178, 207, 208, 209,
    227, 228, 229, 353, 368, 369, 441, 453, 550, 588, 614, 633, 663
};

int tr_npc_town_attack_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(town_attack_types) / sizeof(town_attack_types[0]); i++) {
        if (town_attack_types[i] == type)
            return 1;
    }
    return 0;
}

static int is_like_town(const tr_tick_npc_t *npc)
{
    if (tr_npc_sets_acts_like_town_npc(npc->type))
        return 1;
    return npc->town_npc ? 1 : 0;
}

static int identity_game_mode(const tr_tick_sim_t *sim)
{
    const tr_ck_json_t *id;
    int32_t i;

    /* identity.game_mode stands in for Main.GameModeInfo. GameModeData.cs. */
    if (!sim || !sim->ck || !sim->ck->identity.json)
        return 0;
    id = sim->ck->identity.json;
    if (id->kind != TR_CK_JSON_OBJECT)
        return 0;
    for (i = 0; i < id->count; i++) {
        if (!id->keys[i] || strcmp(id->keys[i], "game_mode") != 0)
            continue;
        if (id->items[i].kind == TR_CK_JSON_I64)
            return (int)id->items[i].i64;
        return 0;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. */
    int mode;
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    mode = identity_game_mode(sim);
    if (mode == 1 || mode == 2)
        return 1;
    return 0;
}

static float town_npc_damage_mul(const tr_tick_sim_t *sim)
{
    /* Main.GameModeInfo.TownNPCDamageMultiplier. GameModeData.cs 12-46. */
    int mode = identity_game_mode(sim);
    if (mode == 1)
        return 1.5f;
    if (mode == 2)
        return 1.75f;
    if (mode == 3)
        return 2.0f;
    return 1.0f;
}

static int party_is_up(const tr_tick_sim_t *sim)
{
    /* BirthdayParty.PartyIsUp. BirthdayParty.cs 19-24. */
    if (sim->world.birthday_party_genuine_party)
        return 1;
    return sim->world.birthday_party_manual_party ? 1 : 0;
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
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static void vec_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize. Vector2.cs 198-203. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *ox = x * val;
    *oy = y * val;
}

static int vec_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (x != x)
        return 1;
    if (y != y)
        return 1;
    return 0;
}

static int32_t f32_sign(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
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

static float f32_clamp(float v, float lo, float hi)
{
    /* MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int32_t to_tile_coord(float x)
{
    /* Vector2.ToTileCoordinates. Utils.cs 1035. */
    return tr_f32_to_i32(x) >> 4;
}

static int32_t to_tile_coord_d(double x)
{
    return tr_f64_to_i32(x) >> 4;
}

static int can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage)
        return 0;
    if (npc->friendly)
        return 0;
    if (npc->immortal)
        return 0;
    return 1;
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

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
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

/* WorldGen.SolidTile. WorldGen.cs 51917. OOB is false. */
static int solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint16_t t;
    if (!sim || !sim->ck)
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    if (!tile_active(w, x, y))
        return 0;
    t = tile_type_at(w, x, y);
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
        return 0;
    if (tile_half(w, x, y) || tile_slope(w, x, y) != 0)
        return 0;
    if (tile_actuated(w, x, y))
        return 0;
    return 1;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *a,
                           const tr_tick_npc_t *b)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHit(Center, 0, 0, other.Center, 0, 0). NPC.cs 40344. */
    return tr_collision_can_hit(&cq,
                                npc_center_x(a), npc_center_y(a), 0, 0,
                                npc_center_x(b), npc_center_y(b), 0, 0);
}

static int can_hit_line_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *a,
                                const tr_tick_npc_t *b)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHitLine(Center, 0, 0, other.Center, 0, 0). NPC.cs 42091. */
    return tr_collision_can_hit_line(&cq,
                                     npc_center_x(a), npc_center_y(a), 0, 0,
                                     npc_center_x(b), npc_center_y(b), 0, 0);
}

static int can_hit_rects(tr_tick_sim_t *sim, const tr_tick_npc_t *a,
                         const tr_tick_npc_t *b)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHit(position, width, height, other.position, ...). NPC.cs 41732. */
    return tr_collision_can_hit(&cq,
                                a->position.x, a->position.y, a->width, a->height,
                                b->position.x, b->position.y, b->width, b->height);
}

static int can_talk(const tr_tick_npc_t *npc)
{
    /* NPC.CanTalk. NPC.cs 773-778. */
    if (!is_like_town(npc) || npc->ai_style != 7 || npc->velocity.y != 0.0f)
        return 0;
    if (tr_npc_sets_is_town_pet(npc->type))
        return 0;
    return 1;
}

static int player_can_talk(const tr_tick_player_t *pl)
{
    /* Player.CanBeTalkedTo. Player.cs 2713-2718. ShouldNotDraw is unbound 0. */
    if (!pl->active || pl->dead)
        return 0;
    return pl->stealth == 1.0f;
}

static int to_dir_int(int cond)
{
    /* Boolean.ToDirectionInt. true -> 1, false -> -1. */
    return cond ? 1 : -1;
}

static void random_vector2(tr_tick_sim_t *sim, float min_v, float max_v,
                           uint32_t site, float *ox, float *oy)
{
    /* Utils.RandomVector2. Utils.cs 1422. */
    float span = max_v - min_v;
    *ox = span * (float)tr_rng_next_double(&sim->main_rand, site) + min_v;
    *oy = span * (float)tr_rng_next_double(&sim->main_rand, site) + min_v;
}

static int npc_find_buff(const tr_tick_npc_t *npc, int32_t type)
{
    /* NPC.FindBuffIndex. NPC.cs 73366-73376. */
    int32_t i;
    for (i = 0; i < 20; i++) {
        if (npc->buff_time[i] >= 1 && npc->buff_type[i] == type)
            return i;
    }
    return -1;
}

static int lycanthrope(const tr_tick_sim_t *sim)
{
    /* NPC.ShouldBestiaryGirlBeLycantrope. NPC.cs 76426-76435. */
    if (!sim->world.blood_moon || sim->world.day_time) {
        if (sim->world.moon_phase == 0)
            return sim->world.day_time ? 0 : 1;
        return 0;
    }
    return 1;
}

static int spawn_town_proj(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           float x, float y, float vx, float vy,
                           int32_t proj_type, int32_t damage, float knock_back,
                           float ai0, float ai1, float ai2, int32_t time_left)
{
    int32_t slot = -1;
    int rc;
    tr_tick_projectile_t *proj;

    rc = tr_projectile_new(sim, x, y, vx, vy, proj_type, damage, knock_back,
                           sim->world.my_player, ai0, ai1, ai2, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "town NewProjectile slot NPC.cs 41173");
    proj = &sim->projectiles[slot];
    proj->npc_proj = 1;
    proj->no_drop_item = 1;
    if (time_left >= 0)
        proj->time_left = time_left;
    return TR_TICK_OK;
}

static int spawn_town_proj_center(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  float vx, float vy, int32_t proj_type,
                                  int32_t damage, float knock_back,
                                  float ai0, float ai1, float ai2,
                                  int32_t time_left)
{
    float x = npc_center_x(npc) + (float)(npc->sprite_direction * 16);
    float y = npc_center_y(npc) - 2.0f;
    return spawn_town_proj(sim, npc, x, y, vx, vy, proj_type, damage, knock_back,
                           ai0, ai1, ai2, time_left);
}

static int apply_town_damage(tr_tick_sim_t *sim, int32_t *damage)
{
    /* NPC.cs 41145-41148 / 41415-41418 / 41565-41568 / 41713-41716. */
    if (expert_mode(sim))
        *damage = tr_f32_to_i32((float)(*damage) * town_npc_damage_mul(sim));
    return TR_TICK_OK;
}

typedef int (*plot_fn)(void *ctx, int32_t x, int32_t y);

static int plot_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                     plot_fn plot, void *ctx, int jump)
{
    /* Utils.PlotLine. Utils.cs 1260-1304. */
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int32_t tmp;

    if (x0 == x1 && y0 == y1)
        return plot(ctx, x0, y0);
    flag = i32_abs(y1 - y0) > i32_abs(x1 - x0);
    if (flag) {
        tmp = x0; x0 = y0; y0 = tmp;
        tmp = x1; x1 = y1; y1 = tmp;
    }
    num = i32_abs(x1 - x0);
    num2 = i32_abs(y1 - y0);
    num3 = num / 2;
    num4 = y0;
    num5 = (x0 < x1) ? 1 : -1;
    num6 = (y0 < y1) ? 1 : -1;
    for (i = x0; i != x1; i += num5) {
        if (flag) {
            if (!plot(ctx, num4, i))
                return 0;
        } else if (!plot(ctx, i, num4)) {
            return 0;
        }
        num3 -= num2;
        if (num3 >= 0)
            continue;
        num4 += num6;
        if (!jump) {
            if (flag) {
                if (!plot(ctx, num4, i))
                    return 0;
            } else if (!plot(ctx, i, num4)) {
                return 0;
            }
        }
        num3 += num;
    }
    return 1;
}

typedef struct {
    tr_tick_sim_t *sim;
    int32_t minx;
    int32_t miny;
    int32_t maxx;
    int32_t maxy;
} plot_outer_t;

static int search_avoided(void *ctx, int32_t x, int32_t y)
{
    /* DelegateMethods.SearchAvoidedByNPCs. DelegateMethods.cs 653-664. */
    tr_tick_sim_t *sim = (tr_tick_sim_t *)ctx;
    const tr_world_t *w;
    uint16_t t;
    if (!tr_worldgen_in_world(x, y, 1, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    if (!tile_active(w, x, y))
        return 1;
    t = tile_type_at(w, x, y);
    if (!tr_tile_sets_avoided_by_npcs((int32_t)t))
        return 1;
    return 0;
}

static int plot_inner_line(void *ctx, int32_t x, int32_t y)
{
    plot_outer_t *o = (plot_outer_t *)ctx;
    return plot_line(x + o->minx, y + o->miny, x + o->maxx, y + o->maxy,
                     search_avoided, o->sim, 0);
}

int tr_npc_plot_tile_line_avoided(tr_tick_sim_t *sim, float sx, float sy,
                                  float ex, float ey, float width)
{
    /* Utils.PlotTileLine. Utils.cs 1334-1347. */
    double num;
    double dx;
    double dy;
    double len;
    double ux;
    double uy;
    double px;
    double py;
    int32_t p0x;
    int32_t p0y;
    int32_t p1x;
    int32_t p1y;
    int32_t p2x;
    int32_t p2y;
    int32_t p3x;
    int32_t p3y;
    plot_outer_t outer;

    num = (double)width / 2.0;
    dx = (double)ex - (double)sx;
    dy = (double)ey - (double)sy;
    len = sqrt(dx * dx + dy * dy);
    if (!(len > 0.0) || len != len) {
        p0x = 0;
        p0y = 0;
        p1x = 0;
        p1y = 0;
        p2x = to_tile_coord(sx);
        p2y = to_tile_coord(sy);
        p3x = to_tile_coord(ex);
        p3y = to_tile_coord(ey);
    } else {
        ux = dx / len;
        uy = dy / len;
        px = (0.0 - uy) * num;
        py = ux * num;
        p0x = to_tile_coord_d((double)sx - px);
        p0y = to_tile_coord_d((double)sy - py);
        p1x = to_tile_coord_d((double)sx + px);
        p1y = to_tile_coord_d((double)sy + py);
        p2x = to_tile_coord(sx);
        p2y = to_tile_coord(sy);
        p3x = to_tile_coord(ex);
        p3y = to_tile_coord(ey);
    }
    outer.sim = sim;
    outer.minx = p0x - p2x;
    outer.miny = p0y - p2y;
    outer.maxx = p1x - p2x;
    outer.maxy = p1y - p2y;
    return plot_line(p2x, p2y, p3x, p3y, plot_inner_line, &outer, 1);
}

/* GetWalkPrediction keepwalking. NPC.cs 42285-42297: blocked by a tile
 * NPCs avoid on the Top-Bottom line, or a standing friendly NPC within
 * 20 px of the hitbox. */
int tr_npc_walk_prediction_keepwalking(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                       int *keepwalking)
{
    int32_t hx, hy, hw, hh;
    int32_t i, n;
    float cx = npc_center_x(npc);

    *keepwalking = !tr_npc_plot_tile_line_avoided(sim, cx, npc->position.y, cx,
                                                  npc->position.y + (float)npc->height,
                                                  (float)npc->width);
    if (*keepwalking)
        return TR_TICK_OK;
    hx = tr_f32_to_i32(npc->position.x) - 20;
    hy = tr_f32_to_i32(npc->position.y);
    hw = npc->width + 40;
    hh = npc->height;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *o = &sim->npcs[i];
        int32_t ox, oy;
        if (!o->active || !o->friendly || i == npc->who_am_i || o->velocity.x != 0.0f)
            continue;
        ox = tr_f32_to_i32(o->position.x);
        oy = tr_f32_to_i32(o->position.y);
        if (ox < hx + hw && hx < ox + o->width && oy < hy + hh && hy < oy + o->height) {
            *keepwalking = 1;
            break;
        }
    }
    return TR_TICK_OK;
}

/* AI_007_TownEntities_GetWalkPrediction. NPC.cs 42279-42341. */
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

static int home_floor_x(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t *out_x)
{
    /* AI_007_FindGoodRestingSpot daytime path. NPC.cs 39808-39828. */
    int32_t fx;
    int32_t fy;
    fx = npc->home_tile_x;
    fy = npc->home_tile_y;
    if (fx == -1 || fy == -1) {
        *out_x = fx;
        return TR_TICK_OK;
    }
    while (!solid_or_sloped(&sim->ck->world, fx, fy)
           && fy < sim->world.max_tiles_y - 20)
        fy++;
    if (!sim->world.day_time)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 night rest for flee NPC.cs 39833");
    *out_x = fx;
    return TR_TICK_OK;
}

int tr_npc_ai_007_search_hostiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                  float num8, int *flag13, int *flag14,
                                  int32_t *num11, int32_t *num12, int32_t *num13)
{
    int32_t m;
    int32_t n;
    int32_t type;
    float num9 = -1.0f;
    float num10 = -1.0f;
    float num15;
    int pretty;
    int attack_type;

    *flag13 = 0;
    *flag14 = 0;
    *num11 = 0;
    *num12 = -1;
    *num13 = -1;
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 search has no sim");

    type = npc->type;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;

    /* AI_007 saved-* flags. NPC.cs 40094-40118. Lives here because
     * ai_style_007.c cannot be edited from this lane. */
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

    /* UpdateNPC_CastLights RNG for types this lane reaches. NPC.cs 75295 / 75331.
     * Lighting.AddLight is presentation. The draw lives in npc_update.c for
     * other types; type 209/160 are still missing there, and this is the
     * first AI_007 entry so the draw order matches the oracle phase. */
    if (type == 160)
        (void)tr_rng_next_range(&sim->main_rand, 28, 42, 75297u);
    if (type == 209)
        (void)tr_rng_next_range(&sim->main_rand, 28, 42, 75332u);

    /* NPC.cs 40342-40377. Loop Main.npc[0..199]. */
    for (m = 0; m < n; m++) {
        tr_tick_npc_t *other = &sim->npcs[m];
        float dist;
        float num14;
        int flag15;

        if (!other->active)
            continue;
        if (other->friendly)
            continue;
        if (other->damage <= 0)
            continue;
        dist = vec_dist(npc_center_x(other), npc_center_y(other),
                        npc_center_x(npc), npc_center_y(npc));
        if (!(dist < num8))
            continue;
        if (type == 453 && tr_npc_sets_skeletons(other->type))
            continue;
        if (!other->no_tile_collide && !can_hit_centers(sim, npc, other))
            continue;
        /* NPCLoader.CanHitNPC. Vanilla GlobalNPC returns true. */
        flag15 = can_be_chased(other);
        *flag13 = 1;
        num14 = npc_center_x(other) - npc_center_x(npc);
        if (type == 614) {
            /* Explosive Bunny swaps left/right tracking. NPC.cs 40352-40363. */
            if (num14 < 0.0f && (num9 == -1.0f || num14 > num9)) {
                num10 = num14;
                *num13 = m;
            }
            if (num14 > 0.0f && (num10 == -1.0f || num14 < num10)) {
                num9 = num14;
                *num12 = m;
            }
            continue;
        }
        if (num14 < 0.0f && (num9 == -1.0f || num14 > num9)) {
            num9 = num14;
            if (flag15)
                *num12 = m;
        }
        if (num14 > 0.0f && (num10 == -1.0f || num14 < num10)) {
            num10 = num14;
            if (flag15)
                *num13 = m;
        }
    }

    if (!*flag13)
        return TR_TICK_OK;

    /* NPC.cs 40379-40380. */
    if (num9 == -1.0f)
        *num11 = 1;
    else if (num10 != -1.0f)
        *num11 = to_dir_int(num10 < (0.0f - num9));
    else
        *num11 = -1;

    num15 = 0.0f;
    if (num9 != -1.0f)
        num15 = 0.0f - num9;
    if (num15 == 0.0f || (num10 < num15 && num10 > 0.0f))
        num15 = num10;

    if (npc->ai[0] == 8.0f) {
        /* NPC.cs 40388-40396. */
        if (npc->direction == -(*num11)) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 300.0f
                + (float)tr_rng_next_max(&sim->main_rand, 300, 40391u);
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[0] == 10.0f || npc->ai[0] == 12.0f || npc->ai[0] == 13.0f
        || npc->ai[0] == 14.0f || npc->ai[0] == 15.0f)
        return TR_TICK_OK;

    pretty = tr_npc_sets_pretty_safe(type);
    attack_type = tr_npc_sets_attack_type(type);
    if (pretty != -1 && (float)pretty < num15) {
        /* PrettySafe: hostile is far enough to fight instead of flee. NPC.cs 40398. */
        *flag13 = 0;
        *flag14 = attack_type > -1 ? 1 : 0;
        return TR_TICK_OK;
    }

    if (npc->ai[0] != 1.0f) {
        /* NPC.cs 40402-40426. */
        int32_t num6;
        int32_t floor_x = 0;
        int32_t tile_x;
        int32_t tile_y;
        int flag6;
        int flag7;
        int flag9;
        int drowning;
        int keepwalking = 0;
        int avoid_falling = 0;
        int rc;

        num6 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        flag6 = (type == 616 || type == 617 || type == 625);
        flag7 = (type == 361 || type == 445 || type == 687);
        flag9 = flag6 || flag7;
        drowning = npc->wet && !flag9;
        tile_x = tr_f32_to_i32(
            (npc->position.x + (float)(npc->width / 2)
             + (float)(15 * npc->direction)) / 16.0f);
        tile_y = tr_f32_to_i32(
            (npc->position.y + (float)npc->height - 16.0f) / 16.0f);
        rc = home_floor_x(sim, npc, &floor_x);
        if (rc != TR_TICK_OK)
            return rc;
        rc = get_walk_prediction(sim, npc, num6, floor_x, flag9, drowning,
                                 tile_x, tile_y, &keepwalking, &avoid_falling);
        if (rc != TR_TICK_OK)
            return rc;
        if (!avoid_falling) {
            if (npc->ai[0] == 3.0f || npc->ai[0] == 4.0f
                || npc->ai[0] == 16.0f || npc->ai[0] == 17.0f) {
                int32_t other = tr_f32_to_i32(npc->ai[2]);
                if (other >= 0 && other < sim->npc_count
                    && other < TR_TICK_SIM_NPC_CAP
                    && sim->npcs[other].active) {
                    sim->npcs[other].ai[0] = 1.0f;
                    sim->npcs[other].ai[1] = 120.0f
                        + (float)tr_rng_next_max(&sim->main_rand, 120, 40412u);
                    sim->npcs[other].ai[2] = 0.0f;
                    sim->npcs[other].local_ai[3] = 0.0f;
                    sim->npcs[other].direction = -(*num11);
                    sim->npcs[other].net_update = 1;
                }
            }
            npc->ai[0] = 1.0f;
            npc->ai[1] = 120.0f
                + (float)tr_rng_next_max(&sim->main_rand, 120, 40421u);
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->direction = -(*num11);
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->direction != -(*num11)) {
        npc->direction = -(*num11);
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int attack_state_10(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num2,
                           int flag13, int32_t num11, int32_t num12,
                           int32_t num13)
{
    /* AttackType 0 thrown. NPC.cs 41000-41188. */
    int32_t type = npc->type;
    int32_t num36 = 0;
    int32_t num37 = 0;
    float knock_back = 0.0f;
    float num38 = 0.0f;
    int32_t num39 = 0;
    int32_t num40 = 0;
    int32_t max_value = 0;
    float num41 = 0.0f;
    float num42;
    float num43 = 0.0f;
    int32_t attack_time = tr_npc_sets_attack_time(type);
    int rc;

    num42 = (float)tr_npc_sets_danger_detect_range(type);
    if ((float)attack_time == npc->ai[1]) {
        npc->frame_counter = 0.0;
        npc->local_ai[3] = 0.0f;
    }

    if (type == 38) {
        num36 = 30;
        num38 = 6.0f;
        num37 = 20;
        num39 = 10;
        num40 = 180;
        max_value = 120;
        num41 = 16.0f;
        knock_back = 7.0f;
    } else if (type == 633) {
        num36 = 880;
        num38 = 24.0f;
        num37 = 15;
        num39 = 1;
        num41 = 0.0f;
        knock_back = 7.0f;
        num40 = 15;
        max_value = 10;
        if (lycanthrope(sim)) {
            num36 = 929;
            num37 = tr_f32_to_i32((float)num37 * 1.5f);
        }
    } else if (type == 550) {
        num36 = 669;
        num38 = 6.0f;
        num37 = 24;
        num39 = 10;
        num40 = 120;
        max_value = 60;
        num41 = 16.0f;
        knock_back = 9.0f;
    } else if (type == 588) {
        num36 = 721;
        num38 = 8.0f;
        num37 = 15;
        num39 = 5;
        num40 = 20;
        max_value = 10;
        num41 = 16.0f;
        knock_back = 9.0f;
    } else if (type == 208) {
        num36 = 588;
        num38 = 6.0f;
        num37 = 30;
        num39 = 10;
        num40 = 60;
        max_value = 120;
        num41 = 16.0f;
        knock_back = 6.0f;
    } else if (type == 17) {
        num36 = 48;
        num38 = 9.0f;
        num37 = 12;
        num39 = 10;
        num40 = 60;
        max_value = 60;
        num41 = 16.0f;
        knock_back = 1.5f;
    } else if (type == 369) {
        num36 = 520;
        num38 = 12.0f;
        num37 = 10;
        num39 = 10;
        num40 = 0;
        max_value = 1;
        num41 = 16.0f;
        knock_back = 3.0f;
    } else if (type == 453) {
        num36 = 21;
        num38 = 14.0f;
        num37 = 14;
        num39 = 10;
        num40 = 0;
        max_value = 1;
        num41 = 16.0f;
        knock_back = 3.0f;
    } else if (type == 107) {
        num36 = 24;
        num38 = 5.0f;
        num37 = 15;
        num39 = 10;
        num40 = 60;
        max_value = 60;
        num41 = 16.0f;
        knock_back = 1.0f;
    } else if (type == 124) {
        num36 = 582;
        num38 = 10.0f;
        num37 = 11;
        num39 = 1;
        num40 = 30;
        max_value = 30;
        knock_back = 3.5f;
    } else if (type == 18) {
        num36 = 583;
        num38 = 8.0f;
        num37 = 8;
        num39 = 1;
        num40 = 15;
        max_value = 10;
        knock_back = 2.0f;
        num41 = 10.0f;
    } else if (type == 142) {
        num36 = 589;
        num38 = 7.0f;
        num37 = 22;
        num39 = 1;
        num40 = 10;
        max_value = 1;
        knock_back = 2.0f;
        num41 = 10.0f;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 thrown type=%d NPC.cs 41016",
                                (int)type);
    }

    rc = apply_town_damage(sim, &num37);
    if (rc != TR_TICK_OK)
        return rc;
    num37 = tr_f32_to_i32((float)num37 * num2);
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    npc->local_ai[3] += 1.0f;

    if (npc->local_ai[3] == (float)num39 && sim->world.net_mode != 1) {
        float vec_x = 0.0f;
        float vec_y = -1.0f;
        float rx;
        float ry;
        float dest_x;
        float dest_y;
        float dist;
        float t;
        if (num11 == 1 && npc->sprite_direction == 1 && num13 != -1
            && num13 >= 0 && num13 < sim->npc_count
            && num13 < TR_TICK_SIM_NPC_CAP) {
            dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                            npc_center_x(&sim->npcs[num13]),
                            npc_center_y(&sim->npcs[num13]));
            t = (num42 == 0.0f) ? 1.0f : f32_clamp(dist / num42, 0.0f, 1.0f);
            dest_x = npc_center_x(&sim->npcs[num13]);
            dest_y = npc_center_y(&sim->npcs[num13]) + (0.0f - num41) * t;
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (num11 == -1 && npc->sprite_direction == -1 && num12 != -1
            && num12 >= 0 && num12 < sim->npc_count
            && num12 < TR_TICK_SIM_NPC_CAP) {
            dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                            npc_center_x(&sim->npcs[num12]),
                            npc_center_y(&sim->npcs[num12]));
            t = (num42 == 0.0f) ? 1.0f : f32_clamp(dist / num42, 0.0f, 1.0f);
            dest_x = npc_center_x(&sim->npcs[num12]);
            dest_y = npc_center_y(&sim->npcs[num12]) + (0.0f - num41) * t;
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (vec_has_nans(vec_x, vec_y)
            || f32_sign(vec_x) != npc->sprite_direction) {
            vec_x = (float)npc->sprite_direction;
            vec_y = -1.0f;
        }
        vec_x *= num38;
        vec_y *= num38;
        random_vector2(sim, 0.0f - num43, num43, 41168u, &rx, &ry);
        vec_x += rx;
        vec_y += ry;
        if (type == 124) {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num36, num37,
                                        knock_back, 0.0f, (float)npc->who_am_i,
                                        (float)npc->town_npc_variation_index, -1);
        } else if (type == 142) {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num36, num37,
                                        knock_back, 0.0f,
                                        (float)tr_rng_next_max(&sim->main_rand,
                                                               5, 41173u),
                                        0.0f, -1);
        } else {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num36, num37,
                                        knock_back, 0.0f, 0.0f, 0.0f,
                                        type == 588 ? 480 : -1);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = (npc->local_ai[2] == 8.0f && flag13) ? 8.0f : 0.0f;
        npc->ai[1] = (float)num40
            + (float)tr_rng_next_max(&sim->main_rand, max_value, 41184u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(num40 / 2)
            + (float)tr_rng_next_max(&sim->main_rand, max_value, 41186u);
        npc->local_ai[1] = npc->local_ai[3];
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int attack_state_12(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num2,
                           int flag13, int32_t num11, int32_t num12,
                           int32_t num13)
{
    /* AttackType 1 shoot. NPC.cs 41190-41460. */
    int32_t type = npc->type;
    int32_t num45 = 0;
    int32_t num46 = 0;
    float num47 = 0.0f;
    int32_t num48 = 0;
    int32_t num49 = 0;
    int32_t max_value2 = 0;
    float knock_back2 = 0.0f;
    float num50 = 0.0f;
    int flag24 = 0;
    float num51 = 0.0f;
    int32_t num52 = -1;
    int32_t attack_time = tr_npc_sets_attack_time(type);
    int rc;
    int filled = 0;

    if ((float)attack_time == npc->ai[1]) {
        npc->frame_counter = 0.0;
        npc->local_ai[3] = 0.0f;
    }

    if (num11 == 1 && npc->sprite_direction == 1)
        num52 = num13;
    if (num11 == -1 && npc->sprite_direction == -1)
        num52 = num12;

    if (type == 19) {
        num45 = 14;
        num47 = 13.0f;
        num46 = 24;
        num49 = 14;
        max_value2 = 4;
        knock_back2 = 3.0f;
        num48 = 1;
        num51 = 0.5f;
        if ((float)attack_time == npc->ai[1]) {
            npc->frame_counter = 0.0;
            npc->local_ai[3] = 0.0f;
        }
        if (sim->world.hard_mode) {
            num46 = 15;
            if (npc->local_ai[3] > (float)num48) {
                num48 = 10;
                flag24 = 1;
            }
            if (npc->local_ai[3] > (float)num48) {
                num48 = 20;
                flag24 = 1;
            }
            if (npc->local_ai[3] > (float)num48) {
                num48 = 30;
                flag24 = 1;
            }
        }
        filled = 1;
    } else if (type == 227) {
        num45 = 587;
        num47 = 10.0f;
        num46 = 8;
        num49 = 10;
        max_value2 = 1;
        knock_back2 = 1.75f;
        num48 = 1;
        num51 = 0.5f;
        if (npc->local_ai[3] > (float)num48) {
            num48 = 12;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 24;
            flag24 = 1;
        }
        if (sim->world.hard_mode)
            num46 += 2;
        filled = 1;
    } else if (type == 368) {
        num45 = 14;
        num47 = 13.0f;
        num46 = 24;
        num49 = 12;
        max_value2 = 5;
        knock_back2 = 2.0f;
        num48 = 1;
        num51 = 0.2f;
        if (sim->world.hard_mode) {
            num46 = 30;
            num45 = 357;
        }
        filled = 1;
    } else if (type == 22) {
        num47 = 10.0f;
        num46 = 8;
        num48 = 1;
        if (sim->world.hard_mode) {
            num45 = 2;
            num49 = 15;
            max_value2 = 10;
            num46 += 6;
        } else {
            num45 = 1;
            num49 = 30;
            max_value2 = 20;
        }
        knock_back2 = 2.75f;
        num50 = 4.0f;
        num51 = 0.7f;
        filled = 1;
    } else if (type == 228) {
        num45 = 267;
        num47 = 14.0f;
        num46 = 20;
        num48 = 1;
        num49 = 10;
        max_value2 = 1;
        knock_back2 = 3.0f;
        num50 = 6.0f;
        num51 = 0.4f;
        filled = 1;
    } else if (type == 178) {
        num45 = 242;
        num47 = 13.0f;
        num46 = sim->world.hard_mode ? 15 : 11;
        num49 = 10;
        max_value2 = 1;
        knock_back2 = 2.0f;
        num48 = 1;
        if (npc->local_ai[3] > (float)num48) {
            num48 = 8;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 16;
            flag24 = 1;
        }
        num51 = 0.3f;
        filled = 1;
    } else if (type == 229) {
        num45 = 14;
        num47 = 14.0f;
        num46 = 24;
        num49 = 10;
        max_value2 = 1;
        knock_back2 = 2.0f;
        num48 = 1;
        num51 = 0.7f;
        if (npc->local_ai[3] > (float)num48) {
            num48 = 16;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 24;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 32;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 40;
            flag24 = 1;
        }
        if (npc->local_ai[3] > (float)num48) {
            num48 = 48;
            flag24 = 1;
        }
        if (npc->local_ai[3] == 0.0f && num52 != -1
            && num52 >= 0 && num52 < sim->npc_count
            && num52 < TR_TICK_SIM_NPC_CAP) {
            float pretty = (float)tr_npc_sets_pretty_safe(type);
            float dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                                  npc_center_x(&sim->npcs[num52]),
                                  npc_center_y(&sim->npcs[num52]));
            if (dist < pretty) {
                num51 = 0.1f;
                num45 = 162;
                num46 = 50;
                knock_back2 = 10.0f;
                num47 = 24.0f;
            }
        }
        filled = 1;
    } else if (type == 209) {
        {
            int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 41379u);
            if (pick == 0)
                num45 = 134;
            else if (pick == 1)
                num45 = 133;
            else
                num45 = 135;
        }
        num48 = 1;
        switch (num45) {
        case 135:
            num47 = 12.0f;
            num46 = 30;
            num49 = 30;
            max_value2 = 10;
            knock_back2 = 7.0f;
            num51 = 0.2f;
            break;
        case 133:
            num47 = 10.0f;
            num46 = 25;
            num49 = 10;
            max_value2 = 1;
            knock_back2 = 6.0f;
            num51 = 0.2f;
            break;
        case 134:
            num47 = 13.0f;
            num46 = 20;
            num49 = 20;
            max_value2 = 10;
            knock_back2 = 4.0f;
            num51 = 0.1f;
            break;
        }
        filled = 1;
    }

    if (!filled)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 shoot type=%d NPC.cs 41216",
                                (int)type);

    rc = apply_town_damage(sim, &num46);
    if (rc != TR_TICK_OK)
        return rc;
    num46 = tr_f32_to_i32((float)num46 * num2);
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    npc->local_ai[3] += 1.0f;

    if (npc->local_ai[3] == (float)num48 && sim->world.net_mode != 1) {
        float vec_x = 0.0f;
        float vec_y = 0.0f;
        float rx;
        float ry;
        if (num52 != -1 && num52 >= 0 && num52 < sim->npc_count
            && num52 < TR_TICK_SIM_NPC_CAP) {
            tr_tick_npc_t *tgt = &sim->npcs[num52];
            float dest_x = npc_center_x(tgt);
            float dest_y = npc_center_y(tgt) + (0.0f - num50);
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (vec_has_nans(vec_x, vec_y)
            || f32_sign(vec_x) != npc->sprite_direction) {
            vec_x = (float)npc->sprite_direction;
            vec_y = 0.0f;
        }
        vec_x *= num47;
        vec_y *= num47;
        random_vector2(sim, 0.0f - num51, num51, 41435u, &rx, &ry);
        vec_x += rx;
        vec_y += ry;
        if (type == 227) {
            float ai1 = (float)tr_rng_next_max(&sim->main_rand, 12, 41440u)
                / 6.0f;
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num45, num46,
                                        knock_back2, 0.0f, ai1, 0.0f, -1);
        } else {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num45, num46,
                                        knock_back2, 0.0f, 0.0f, 0.0f, -1);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->local_ai[3] == (float)num48 && flag24 && num52 != -1
        && num52 >= 0 && num52 < sim->npc_count
        && num52 < TR_TICK_SIM_NPC_CAP) {
        float vx;
        float vy;
        vec_normalize(npc_center_x(&sim->npcs[num52]) - npc_center_x(npc),
                      npc_center_y(&sim->npcs[num52]) - npc_center_y(npc),
                      &vx, &vy);
        if (vy <= 0.5f && vy >= -0.5f)
            npc->ai[2] = vy;
    }

    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = (npc->local_ai[2] == 8.0f && flag13) ? 8.0f : 0.0f;
        npc->ai[1] = (float)num49
            + (float)tr_rng_next_max(&sim->main_rand, max_value2, 41455u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(num49 / 2)
            + (float)tr_rng_next_max(&sim->main_rand, max_value2, 41457u);
        npc->local_ai[1] = npc->local_ai[3];
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int attack_state_13(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Nurse heal shot. NPC.cs 41461-41486. */
    int32_t attack_time = tr_npc_sets_attack_time(npc->type);
    int rc;
    int32_t tgt;

    npc->velocity.x *= 0.8f;
    if ((float)attack_time == npc->ai[1])
        npc->frame_counter = 0.0;
    npc->ai[1] -= 1.0f;
    npc->local_ai[3] += 1.0f;
    if (npc->local_ai[3] == 1.0f && sim->world.net_mode != 1) {
        float vec_x = (float)npc->sprite_direction;
        float vec_y = -1.0f;
        tgt = tr_f32_to_i32(npc->ai[2]);
        if (tgt >= 0 && tgt < sim->npc_count && tgt < TR_TICK_SIM_NPC_CAP) {
            float dest_x = npc_center_x(&sim->npcs[tgt]);
            float dest_y = npc_center_y(&sim->npcs[tgt]) - 20.0f;
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (vec_has_nans(vec_x, vec_y)
            || f32_sign(vec_x) == -npc->sprite_direction) {
            vec_x = (float)npc->sprite_direction;
            vec_y = -1.0f;
        }
        vec_x *= 8.0f;
        vec_y *= 8.0f;
        rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, 584, 0, 0.0f,
                                    npc->ai[2], 0.0f, 0.0f, -1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 10.0f
            + (float)tr_rng_next_max(&sim->main_rand, 10, 41481u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = 5.0f
            + (float)tr_rng_next_max(&sim->main_rand, 10, 41483u);
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int attack_state_14(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num2,
                           int flag13, int32_t num11, int32_t num12,
                           int32_t num13)
{
    /* AttackType 2 magic. NPC.cs 41487-41653. */
    int32_t type = npc->type;
    int32_t num55 = 0;
    int32_t num56 = 0;
    float num57 = 0.0f;
    int32_t num58 = 0;
    int32_t num59 = 0;
    int32_t max_value3 = 0;
    float knock_back3 = 0.0f;
    float num60 = 0.0f;
    float num61;
    float num62 = 1.0f;
    float num63 = 0.0f;
    int32_t num64 = -1;
    int32_t attack_time = tr_npc_sets_attack_time(type);
    int filled = 0;
    int rc;

    num61 = (float)tr_npc_sets_danger_detect_range(type);
    if ((float)attack_time == npc->ai[1]) {
        npc->frame_counter = 0.0;
        npc->local_ai[3] = 0.0f;
    }
    if (num11 == 1 && npc->sprite_direction == 1)
        num64 = num13;
    if (num11 == -1 && npc->sprite_direction == -1)
        num64 = num12;

    if (type == 54) {
        num55 = 585;
        num57 = 10.0f;
        num56 = 16;
        num58 = 30;
        num59 = 20;
        max_value3 = 15;
        knock_back3 = 2.0f;
        num63 = 1.0f;
        filled = 1;
    } else if (type == 108) {
        num55 = 15;
        num57 = 6.0f;
        num56 = 18;
        num58 = 15;
        num59 = 15;
        max_value3 = 5;
        knock_back3 = 3.0f;
        num60 = 20.0f;
        filled = 1;
    } else if (type == 160) {
        num55 = 590;
        num56 = 40;
        num58 = 15;
        num59 = 10;
        max_value3 = 1;
        knock_back3 = 3.0f;
        while (npc->local_ai[3] > (float)num58)
            num58 += 15;
        filled = 1;
    } else if (type == 663) {
        num55 = 950;
        num56 = sim->world.hard_mode ? 20 : 15;
        num58 = 15;
        num59 = 0;
        max_value3 = 0;
        knock_back3 = 3.0f;
        while (npc->local_ai[3] > (float)num58)
            num58 += 10;
        filled = 1;
    } else if (type == 20) {
        num55 = 586;
        num58 = 24;
        num59 = 10;
        max_value3 = 1;
        knock_back3 = 3.0f;
        filled = 1;
    }
    if (!filled)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 magic type=%d NPC.cs 41511",
                                (int)type);

    rc = apply_town_damage(sim, &num56);
    if (rc != TR_TICK_OK)
        return rc;
    num56 = tr_f32_to_i32((float)num56 * num2);
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    npc->local_ai[3] += 1.0f;

    if (npc->local_ai[3] == (float)num58 && sim->world.net_mode != 1) {
        float vec_x = 0.0f;
        float vec_y = 0.0f;
        float rx;
        float ry;
        if (num64 != -1 && num64 >= 0 && num64 < sim->npc_count
            && num64 < TR_TICK_SIM_NPC_CAP) {
            float dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                                  npc_center_x(&sim->npcs[num64]),
                                  npc_center_y(&sim->npcs[num64]));
            float t = (num61 == 0.0f) ? 1.0f
                : f32_clamp(dist / num61, 0.0f, 1.0f);
            float dest_x = npc_center_x(&sim->npcs[num64]);
            float dest_y = npc_center_y(&sim->npcs[num64])
                + (0.0f - num60) * t;
            vec_normalize(dest_x - npc_center_x(npc),
                          dest_y - npc_center_y(npc), &vec_x, &vec_y);
        }
        if (vec_has_nans(vec_x, vec_y)
            || f32_sign(vec_x) != npc->sprite_direction) {
            vec_x = (float)npc->sprite_direction;
            vec_y = 0.0f;
        }
        vec_x *= num57;
        vec_y *= num57;
        random_vector2(sim, 0.0f - num63, num63, 41585u, &rx, &ry);
        vec_x += rx;
        vec_y += ry;
        if (type == 108) {
            static const int32_t wizard_n[7] = { 1, 1, 1, 1, 2, 2, 3 };
            int32_t num65 = wizard_n[tr_rng_next_max(&sim->main_rand, 7, 41587u)];
            int32_t num66;
            for (num66 = 0; num66 < num65; num66++) {
                float ox;
                float oy;
                random_vector2(sim, -3.4f, 3.4f, 41589u, &ox, &oy);
                rc = spawn_town_proj_center(sim, npc, vec_x + ox, vec_y + oy,
                                            num55, num56, knock_back3,
                                            0.0f, 0.0f,
                                            (float)npc->town_npc_variation_index,
                                            -1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 160) {
            if (num64 != -1 && num64 >= 0 && num64 < sim->npc_count
                && num64 < TR_TICK_SIM_NPC_CAP) {
                tr_tick_npc_t *tgt = &sim->npcs[num64];
                int32_t num68 = 10;
                float px;
                float py;
                float ox;
                float oy;
                random_vector2(sim, 0.0f, 1.0f, 41600u, &ox, &oy);
                px = tgt->position.x - (float)tgt->width * 2.0f
                    + (float)tgt->width * ox * 5.0f;
                py = tgt->position.y - (float)tgt->height * 2.0f
                    + (float)tgt->height * oy * 5.0f;
                while (num68 > 0
                       && solid_tile(sim, to_tile_coord(px), to_tile_coord(py))) {
                    num68--;
                    random_vector2(sim, 0.0f, 1.0f, 41604u, &ox, &oy);
                    px = tgt->position.x - (float)tgt->width * 2.0f
                        + (float)tgt->width * ox * 5.0f;
                    py = tgt->position.y - (float)tgt->height * 2.0f
                        + (float)tgt->height * oy * 5.0f;
                }
                rc = spawn_town_proj(sim, npc, px, py, 0.0f, 0.0f, num55, num56,
                                     knock_back3, 0.0f, 0.0f,
                                     (float)npc->town_npc_variation_index, -1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 663) {
            if (num64 != -1 && num64 >= 0 && num64 < sim->npc_count
                && num64 < TR_TICK_SIM_NPC_CAP) {
                tr_tick_npc_t *tgt = &sim->npcs[num64];
                int32_t num70 = 5;
                float px;
                float py;
                float ox;
                float oy;
                random_vector2(sim, 0.0f, 1.0f, 41614u, &ox, &oy);
                px = tgt->position.x + (float)tgt->width * ox;
                py = tgt->position.y + (float)tgt->height * oy;
                while (num70 > 0
                       && solid_tile(sim, to_tile_coord(px), to_tile_coord(py))) {
                    num70--;
                    random_vector2(sim, 0.0f, 1.0f, 41618u, &ox, &oy);
                    px = tgt->position.x + (float)tgt->width * ox;
                    py = tgt->position.y + (float)tgt->height * oy;
                }
                rc = spawn_town_proj(sim, npc, px, py, 0.0f, 0.0f, num55, num56,
                                     knock_back3, 0.0f, 0.0f,
                                     (float)npc->town_npc_variation_index, -1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 20) {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num55, num56,
                                        knock_back3, 0.0f, (float)npc->who_am_i,
                                        (float)npc->town_npc_variation_index, -1);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            rc = spawn_town_proj_center(sim, npc, vec_x, vec_y, num55, num56,
                                        knock_back3, 0.0f, 0.0f, 0.0f, -1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Lighting.AddLight is presentation. NPC.cs 41638-41642. */
    (void)num62;

    if (npc->ai[1] <= 0.0f) {
        npc->ai[0] = (npc->local_ai[2] == 8.0f && flag13) ? 8.0f : 0.0f;
        npc->ai[1] = (float)num59
            + (float)tr_rng_next_max(&sim->main_rand, max_value3, 41648u);
        npc->ai[2] = 0.0f;
        npc->local_ai[3] = (float)(num59 / 2)
            + (float)tr_rng_next_max(&sim->main_rand, max_value3, 41650u);
        npc->local_ai[1] = npc->local_ai[3];
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static void swing_stats(const tr_tick_npc_t *npc, int32_t swing_max,
                        int32_t swing_current, int32_t aim_dir,
                        int32_t item_width, int32_t item_height,
                        float *out_x, float *out_y)
{
    /* NPC.GetSwingStats. NPC.cs 50378-50456. */
    float zero_x = 0.0f;
    float zero_y = 0.0f;
    float num;
    if ((double)swing_current < (double)swing_max * 0.333) {
        num = 10.0f;
        if (item_width > 32)
            num = 14.0f;
        if (item_width >= 52)
            num = 24.0f;
        if (item_width >= 64)
            num = 28.0f;
        if (item_width >= 92)
            num = 38.0f;
        zero_x = npc_center_x(npc)
            + ((float)item_width * 0.5f - num) * (float)aim_dir;
        zero_y = npc->position.y + 24.0f;
    } else if ((double)swing_current < (double)swing_max * 0.666) {
        num = 10.0f;
        if (item_width > 32)
            num = 18.0f;
        if (item_width >= 52)
            num = 24.0f;
        if (item_width >= 64)
            num = 28.0f;
        if (item_width >= 92)
            num = 38.0f;
        zero_x = npc_center_x(npc)
            + ((float)item_width * 0.5f - num) * (float)aim_dir;
        num = 10.0f;
        if (item_height > 32)
            num = 8.0f;
        if (item_height > 52)
            num = 12.0f;
        if (item_height > 64)
            num = 14.0f;
        zero_y = npc->position.y + num;
    } else {
        num = 6.0f;
        if (item_width > 32)
            num = 14.0f;
        if (item_width >= 48)
            num = 18.0f;
        if (item_width >= 52)
            num = 24.0f;
        if (item_width >= 64)
            num = 28.0f;
        if (item_width >= 92)
            num = 38.0f;
        zero_x = npc_center_x(npc)
            - ((float)item_width * 0.5f - num) * (float)aim_dir;
        num = 10.0f;
        if (item_height > 32)
            num = 10.0f;
        if (item_height > 52)
            num = 12.0f;
        if (item_height > 64)
            num = 14.0f;
        zero_y = npc->position.y + num;
    }
    *out_x = zero_x;
    *out_y = zero_y;
}

static void tweak_swing(int32_t swing_max, int32_t swing_current, int32_t aim_dir,
                        int32_t *rx, int32_t *ry, int32_t *rw, int32_t *rh)
{
    /* NPC.TweakSwingStats. NPC.cs 50460-50477. */
    if ((double)swing_current < (double)swing_max * 0.333) {
        if (aim_dir == -1)
            *rx -= (int32_t)((double)(*rw) * 1.4 - (double)(*rw));
        *rw = (int32_t)((double)(*rw) * 1.4);
        *ry += (int32_t)((double)(*rh) * 0.5);
        *rh = (int32_t)((double)(*rh) * 1.1);
    } else if (!((double)swing_current < (double)swing_max * 0.666)) {
        if (aim_dir == 1)
            *rx -= (int32_t)((double)(*rw) * 1.2);
        *rw *= 2;
        *ry -= (int32_t)((double)(*rh) * 1.4 - (double)(*rh));
        *rh = (int32_t)((double)(*rh) * 1.4);
    }
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int attack_state_15(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num2,
                           int flag13, int32_t num11, int32_t num12,
                           int32_t num13)
{
    /* AttackType 3 melee StrikeNPC. NPC.cs 41654-41782. */
    int32_t type = npc->type;
    int32_t num74 = 0;
    int32_t max_value4 = 0;
    int32_t num75 = 0;
    float num76 = 0.0f;
    int32_t num77 = 0;
    int32_t num78 = 0;
    int32_t attack_time = tr_npc_sets_attack_time(type);
    int filled = 0;
    int rc;

    if ((float)attack_time == npc->ai[1]) {
        npc->frame_counter = 0.0;
        npc->local_ai[3] = 0.0f;
    }

    if (type == 207) {
        num75 = 11;
        num77 = 32;
        num78 = 32;
        num74 = 12;
        max_value4 = 6;
        num76 = 4.25f;
        filled = 1;
    } else if (type == 441) {
        num75 = 9;
        num77 = 28;
        num78 = 28;
        num74 = 9;
        max_value4 = 3;
        num76 = 3.5f;
        if (npc->given_name != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Tax Collector Andrew NPC.cs 41689");
        filled = 1;
    } else if (type == 353) {
        num75 = 10;
        num77 = 32;
        num78 = 32;
        num74 = 15;
        max_value4 = 8;
        num76 = 5.0f;
        filled = 1;
    } else if (tr_npc_sets_is_town_pet(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 town pet melee NPC.cs 41701");
    }
    if (!filled)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_007 melee type=%d NPC.cs 41676",
                                (int)type);

    rc = apply_town_damage(sim, &num75);
    if (rc != TR_TICK_OK)
        return rc;
    num75 = tr_f32_to_i32((float)num75 * num2);
    npc->velocity.x *= 0.8f;
    npc->ai[1] -= 1.0f;
    if (sim->world.net_mode != 1) {
        float sx;
        float sy;
        int32_t rx;
        int32_t ry;
        int32_t rw;
        int32_t rh;
        int32_t my;
        int32_t num79;
        int32_t n;

        swing_stats(npc, attack_time * 2, tr_f32_to_i32(npc->ai[1]),
                    npc->sprite_direction, num77, num78, &sx, &sy);
        rx = tr_f32_to_i32(sx);
        ry = tr_f32_to_i32(sy);
        rw = num77;
        rh = num78;
        if (npc->sprite_direction == -1)
            rx -= num77;
        ry -= num78;
        tweak_swing(attack_time * 2, tr_f32_to_i32(npc->ai[1]),
                    npc->sprite_direction, &rx, &ry, &rw, &rh);
        my = sim->world.my_player;
        if (my < 0 || my >= 256)
            my = 0;
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
        if (n > 200) n = 200;
        for (num79 = 0; num79 < n; num79++) {
            tr_tick_npc_t *nPC2 = &sim->npcs[num79];
            int32_t hx;
            int32_t hy;
            float defense;
            float damage;
            tr_npc_hit_info_t hit;
            int32_t dealt = 0;
            if (!nPC2->active)
                continue;
            if (nPC2->immune[my] != 0)
                continue;
            if (nPC2->dont_take_damage)
                continue;
            if (nPC2->friendly)
                continue;
            if (nPC2->damage <= 0)
                continue;
            hx = tr_f32_to_i32(nPC2->position.x);
            hy = tr_f32_to_i32(nPC2->position.y);
            if (!rect_intersects(rx, ry, rw, rh, hx, hy, nPC2->width, nPC2->height))
                continue;
            if (!nPC2->no_tile_collide && !can_hit_rects(sim, npc, nPC2))
                continue;
            /* StrikeNPCNoInteraction. NPC.cs 41735 / 65569.
             * GetIncomingStrikeModifiers ignoreArmorDebuffs, no variation. */
            defense = (float)nPC2->defense;
            if (defense < 0.0f)
                defense = 0.0f;
            damage = (float)num75 - defense * 0.5f;
            if (damage < 1.0f)
                damage = 1.0f;
            damage *= nPC2->taken_damage_multiplier;
            memset(&hit, 0, sizeof(hit));
            hit.source_damage = num75;
            hit.damage = tr_f32_to_i32(damage);
            if (hit.damage < 1)
                hit.damage = 1;
            hit.crit = 0;
            hit.knockback = num76;
            hit.hit_direction = npc->sprite_direction;
            hit.instant_kill = 0;
            rc = tr_npc_strike_npc_hit(sim, num79, &hit, 0, 1, &dealt);
            if (rc != TR_TICK_OK)
                return rc;
            nPC2->net_update = 1;
            nPC2->immune[my] = tr_f32_to_i32(npc->ai[1]) + 2;
        }
    }

    if (npc->ai[1] <= 0.0f) {
        int flag25 = 0;
        if (flag13) {
            int32_t num80 = -num11;
            tr_collision_query_t cq;
            fill_can_hit(sim, &cq);
            if (!tr_collision_can_hit(&cq,
                                      npc_center_x(npc), npc_center_y(npc), 0, 0,
                                      npc_center_x(npc) + (float)num80 * 32.0f,
                                      npc_center_y(npc), 0, 0)
                || npc->local_ai[2] == 8.0f)
                flag25 = 1;
            if (flag25) {
                int32_t num81 = attack_time;
                int32_t num82 = (num11 == 1) ? num13 : num12;
                int32_t num83 = (num11 == 1) ? num12 : num13;
                if (num82 != -1
                    && (num82 < 0 || num82 >= sim->npc_count
                        || num82 >= TR_TICK_SIM_NPC_CAP
                        || !can_hit_centers(sim, npc, &sim->npcs[num82]))) {
                    if (num83 == -1
                        || num83 < 0 || num83 >= sim->npc_count
                        || num83 >= TR_TICK_SIM_NPC_CAP
                        || !can_hit_centers(sim, npc, &sim->npcs[num83]))
                        num82 = -1;
                    else
                        num82 = num83;
                }
                if (num82 != -1) {
                    npc->ai[0] = 15.0f;
                    npc->ai[1] = (float)num81;
                    npc->ai[2] = 0.0f;
                    npc->local_ai[3] = 0.0f;
                    npc->direction = (npc->position.x < sim->npcs[num82].position.x)
                        ? 1 : -1;
                    npc->net_update = 1;
                } else {
                    flag25 = 0;
                }
            }
        }
        if (!flag25) {
            npc->ai[0] = (npc->local_ai[2] == 8.0f && flag13) ? 8.0f : 0.0f;
            npc->ai[1] = (float)num74
                + (float)tr_rng_next_max(&sim->main_rand, max_value4, 41777u);
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = (float)(num74 / 2)
                + (float)tr_rng_next_max(&sim->main_rand, max_value4, 41779u);
            npc->local_ai[1] = npc->local_ai[3];
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_007_attack_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               float num2, int flag13, int32_t num11,
                               int32_t num12, int32_t num13)
{
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 attack has no sim");
    if (npc->ai[0] == 10.0f)
        return attack_state_10(sim, npc, num2, flag13, num11, num12, num13);
    if (npc->ai[0] == 12.0f)
        return attack_state_12(sim, npc, num2, flag13, num11, num12, num13);
    if (npc->ai[0] == 13.0f)
        return attack_state_13(sim, npc);
    if (npc->ai[0] == 14.0f)
        return attack_state_14(sim, npc, num2, flag13, num11, num12, num13);
    if (npc->ai[0] == 15.0f)
        return attack_state_15(sim, npc, num2, flag13, num11, num12, num13);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_007 ai[0]=%g NPC.cs 40565",
                            (double)npc->ai[0]);
}

static int pick_attack_target(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t num11, int32_t num12, int32_t num13,
                              int use_line, int32_t *out_slot)
{
    int32_t primary = (num11 == 1) ? num13 : num12;
    int32_t secondary = (num11 == 1) ? num12 : num13;
    int hit;

    if (primary != -1) {
        if (primary < 0 || primary >= sim->npc_count
            || primary >= TR_TICK_SIM_NPC_CAP)
            primary = -1;
        else {
            hit = use_line ? can_hit_line_centers(sim, npc, &sim->npcs[primary])
                           : can_hit_centers(sim, npc, &sim->npcs[primary]);
            if (!hit)
                primary = -1;
        }
    }
    if (primary == -1) {
        if (secondary == -1)
            *out_slot = -1;
        else if (secondary < 0 || secondary >= sim->npc_count
                 || secondary >= TR_TICK_SIM_NPC_CAP)
            *out_slot = -1;
        else {
            hit = use_line ? can_hit_line_centers(sim, npc, &sim->npcs[secondary])
                           : can_hit_centers(sim, npc, &sim->npcs[secondary]);
            *out_slot = hit ? secondary : -1;
        }
        return TR_TICK_OK;
    }
    *out_slot = primary;
    return TR_TICK_OK;
}

int tr_npc_ai_007_social_attack(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                int flag3, int flag13, int flag14,
                                int32_t sit_chance, int32_t num11,
                                int32_t num12, int32_t num13)
{
    int flag26;
    int flag27;
    int32_t type;
    int32_t attack_type;
    int32_t attack_chance;
    int32_t attack_time;
    int32_t n;
    int32_t i;
    int can_talk_now;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_007 social has no sim");
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!is_like_town(npc) || flag3)
        return TR_TICK_OK;

    type = npc->type;
    flag26 = (npc->ai[0] < 2.0f && !flag13 && !npc->wet) ? 1 : 0;
    flag27 = ((npc->ai[0] < 2.0f || npc->ai[0] == 8.0f)
              && (flag13 || flag14)) ? 1 : 0;

    if (npc->local_ai[1] > 0.0f)
        npc->local_ai[1] -= 1.0f;
    if (npc->local_ai[1] > 0.0f)
        flag27 = 0;

    if (flag27 && type == 124 && npc->local_ai[0] == 1.0f)
        flag27 = 0;
    if (flag27 && type == 20) {
        /* Dryad party buff scan. NPC.cs 41859-41867. Buff 165 is DryadWard. */
        flag27 = 0;
        n = sim->npc_count;
        if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
        if (n > 200) n = 200;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *nPC3 = &sim->npcs[i];
            float dist;
            if (!nPC3->active || !nPC3->town_npc)
                continue;
            dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                            npc_center_x(nPC3), npc_center_y(nPC3));
            if (dist > 1200.0f)
                continue;
            if (npc_find_buff(nPC3, 165) == -1) {
                flag27 = 1;
                break;
            }
        }
    }

    can_talk_now = can_talk(npc);
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    if (n > 200) n = 200;

    /* Social if/else-if chain. NPC.cs 41870-42046. */
    if (can_talk_now && flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
        && tr_rng_next_max(&sim->main_rand, 300, 41870u) == 0) {
        int32_t num90 = 420;
        if (tr_rng_next_max(&sim->main_rand, 2, 41872u) != 0)
            num90 *= tr_rng_next_range(&sim->main_rand, 1, 3, 41872u);
        else
            num90 *= tr_rng_next_range(&sim->main_rand, 1, 4, 41872u);
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];
            int flag28;
            float dist;
            int32_t num94;
            if (other == npc)
                continue;
            if (!other->active)
                continue;
            if (!(is_like_town(other) && other->ai_style == 7
                  && other->velocity.y == 0.0f))
                continue;
            flag28 = ((other->ai[0] == 1.0f && other->close_door)
                      || (other->ai[0] == 1.0f && other->ai[1] > 200.0f)
                      || other->ai[0] > 1.0f || other->wet) ? 1 : 0;
            if (flag28)
                continue;
            dist = vec_dist(npc_center_x(other), npc_center_y(other),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 100.0f) || !(dist > 20.0f))
                continue;
            if (!can_hit_centers(sim, npc, other))
                continue;
            num94 = to_dir_int(npc->position.x < other->position.x);
            npc->ai[0] = 3.0f;
            npc->ai[1] = (float)num90;
            npc->ai[2] = (float)i;
            npc->direction = num94;
            npc->net_update = 1;
            other->ai[0] = 4.0f;
            other->ai[1] = (float)num90;
            other->ai[2] = (float)npc->who_am_i;
            other->direction = -num94;
            other->net_update = 1;
            break;
        }
    } else if (can_talk_now && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1800, 41894u) == 0) {
        int32_t num95 = 420;
        if (tr_rng_next_max(&sim->main_rand, 2, 41896u) != 0)
            num95 *= tr_rng_next_range(&sim->main_rand, 1, 3, 41896u);
        else
            num95 *= tr_rng_next_range(&sim->main_rand, 1, 4, 41896u);
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *other = &sim->npcs[i];
            int flag29;
            float dist;
            int32_t num99;
            if (other == npc)
                continue;
            if (!other->active)
                continue;
            if (!(is_like_town(other) && other->ai_style == 7
                  && other->velocity.y == 0.0f))
                continue;
            if (tr_npc_sets_is_town_pet(other->type))
                continue;
            flag29 = ((other->ai[0] == 1.0f && other->close_door)
                      || (other->ai[0] == 1.0f && other->ai[1] > 200.0f)
                      || other->ai[0] > 1.0f || other->wet) ? 1 : 0;
            if (flag29)
                continue;
            dist = vec_dist(npc_center_x(other), npc_center_y(other),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 100.0f) || !(dist > 20.0f))
                continue;
            if (!can_hit_centers(sim, npc, other))
                continue;
            num99 = to_dir_int(npc->position.x < other->position.x);
            npc->ai[0] = 16.0f;
            npc->ai[1] = (float)num95;
            npc->ai[2] = (float)i;
            npc->local_ai[2] = (float)tr_rng_next_max(&sim->main_rand, 4, 41907u);
            npc->local_ai[3] = (float)tr_rng_next_max(&sim->main_rand,
                                                      3 - (int32_t)npc->local_ai[2],
                                                      41908u);
            npc->direction = num99;
            npc->net_update = 1;
            other->ai[0] = 17.0f;
            other->ai[1] = (float)num95;
            other->ai[2] = (float)npc->who_am_i;
            other->local_ai[2] = 0.0f;
            other->local_ai[3] = 0.0f;
            other->direction = -num99;
            other->net_update = 1;
            break;
        }
    } else if (!tr_npc_sets_is_town_pet(type) && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1200, 41922u) == 0
               && (type == 208
                   || (party_is_up(sim)
                       && tr_npc_sets_attack_type(type)
                          == tr_npc_sets_attack_type(208)))) {
        int32_t num100 = 300;
        int32_t pn = sim->player_count;
        int32_t p;
        if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
        for (p = 0; p < pn && p < 255; p++) {
            tr_tick_player_t *pl = &sim->players[p];
            float dist;
            float top_x;
            float top_y;
            float pl_top_x;
            float pl_top_y;
            tr_collision_query_t cq;
            if (!pl->active || pl->dead)
                continue;
            dist = vec_dist(pl->position.x + (float)(pl->width / 2),
                            pl->position.y + (float)(pl->height / 2),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 150.0f))
                continue;
            top_x = npc_center_x(npc);
            top_y = npc->position.y;
            pl_top_x = pl->position.x + (float)(pl->width / 2);
            pl_top_y = pl->position.y;
            fill_can_hit(sim, &cq);
            if (!tr_collision_can_hit_line(&cq, top_x, top_y, 0, 0,
                                           pl_top_x, pl_top_y, 0, 0))
                continue;
            npc->ai[0] = 6.0f;
            npc->ai[1] = (float)num100;
            npc->ai[2] = (float)p;
            npc->direction = to_dir_int(npc->position.x < pl->position.x);
            npc->net_update = 1;
            break;
        }
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 41938u) == 0
               && type == 550) {
        int32_t num104 = 300;
        int32_t pn = sim->player_count;
        int32_t p;
        if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
        for (p = 0; p < pn && p < 255; p++) {
            tr_tick_player_t *pl = &sim->players[p];
            float dist;
            float top_x;
            float top_y;
            float pl_top_x;
            float pl_top_y;
            tr_collision_query_t cq;
            if (!pl->active || pl->dead)
                continue;
            dist = vec_dist(pl->position.x + (float)(pl->width / 2),
                            pl->position.y + (float)(pl->height / 2),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 150.0f))
                continue;
            top_x = npc_center_x(npc);
            top_y = npc->position.y;
            pl_top_x = pl->position.x + (float)(pl->width / 2);
            pl_top_y = pl->position.y;
            fill_can_hit(sim, &cq);
            if (!tr_collision_can_hit_line(&cq, top_x, top_y, 0, 0,
                                           pl_top_x, pl_top_y, 0, 0))
                continue;
            npc->ai[0] = 18.0f;
            npc->ai[1] = (float)num104;
            npc->ai[2] = (float)p;
            npc->direction = to_dir_int(npc->position.x < pl->position.x);
            npc->net_update = 1;
            break;
        }
    } else if (!tr_npc_sets_is_town_pet(type) && flag26 && npc->ai[0] == 0.0f
               && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1800, 41954u) == 0) {
        npc->ai[0] = 2.0f;
        npc->ai[1] = 45.0f
            * (float)tr_rng_next_range(&sim->main_rand, 1, 2, 41956u);
        npc->net_update = 1;
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 41959u) == 0
               && type == 229 && !flag14) {
        npc->ai[0] = 11.0f;
        npc->ai[1] = 30.0f
            * (float)tr_rng_next_range(&sim->main_rand, 1, 4, 41961u);
        npc->net_update = 1;
    } else if (flag26 && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 1200, 41964u) == 0) {
        int32_t pn = sim->player_count;
        int32_t p;
        if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
        for (p = 0; p < pn && p < 255; p++) {
            tr_tick_player_t *pl = &sim->players[p];
            float dist;
            float top_x;
            float top_y;
            float pl_top_x;
            float pl_top_y;
            tr_collision_query_t cq;
            if (!player_can_talk(pl))
                continue;
            dist = vec_dist(pl->position.x + (float)(pl->width / 2),
                            pl->position.y + (float)(pl->height / 2),
                            npc_center_x(npc), npc_center_y(npc));
            if (!(dist < 150.0f))
                continue;
            top_x = npc_center_x(npc);
            top_y = npc->position.y;
            pl_top_x = pl->position.x + (float)(pl->width / 2);
            pl_top_y = pl->position.y;
            fill_can_hit(sim, &cq);
            if (!tr_collision_can_hit_line(&cq, top_x, top_y, 0, 0,
                                           pl_top_x, pl_top_y, 0, 0))
                continue;
            npc->ai[0] = 7.0f;
            npc->ai[1] = 220.0f;
            npc->ai[2] = (float)p;
            npc->direction = to_dir_int(npc->position.x < pl->position.x);
            npc->net_update = 1;
            break;
        }
    } else if (flag26 && npc->ai[0] == 1.0f && npc->velocity.y == 0.0f
               && sit_chance > 0
               && tr_rng_next_max(&sim->main_rand, sit_chance, 41980u) == 0) {
        float bx = npc_center_x(npc);
        float by = npc->position.y + (float)npc->height - 2.0f;
        int32_t px = to_tile_coord(bx);
        int32_t py = to_tile_coord(by);
        int flag30 = tr_worldgen_in_world(px, py, 1, sim->world.max_tiles_x,
                                          sim->world.max_tiles_y);
        if (flag30) {
            for (i = 0; i < n; i++) {
                tr_tick_npc_t *o = &sim->npcs[i];
                int32_t ox;
                int32_t oy;
                if (!o->active || o->ai_style != 7 || !o->town_npc
                    || o->ai[0] != 5.0f)
                    continue;
                ox = to_tile_coord(npc_center_x(o));
                oy = to_tile_coord(o->position.y + (float)o->height - 2.0f);
                if (ox == px && oy == py) {
                    flag30 = 0;
                    break;
                }
            }
        }
        if (flag30) {
            int32_t p;
            int32_t pn = sim->player_count;
            if (pn > TR_TICK_SIM_PLAYER_CAP) pn = TR_TICK_SIM_PLAYER_CAP;
            for (p = 0; p < pn && p < 255; p++) {
                tr_tick_player_t *pl = &sim->players[p];
                int32_t cx;
                int32_t cy;
                if (!pl->active || !pl->sitting.is_sitting)
                    continue;
                cx = to_tile_coord(pl->position.x + (float)(pl->width / 2));
                cy = to_tile_coord(pl->position.y + (float)(pl->height / 2));
                if (cx == px && cy == py) {
                    flag30 = 0;
                    break;
                }
            }
        }
        if (flag30) {
            const tr_world_t *w = &sim->ck->world;
            uint16_t tt = tile_type_at(w, px, py);
            int16_t fy = tile_frame_y(w, px, py);
            int16_t fx = tile_frame_x(w, px, py);
            flag30 = tr_tile_sets_can_be_sat_on_for_npcs((int32_t)tt);
            if (flag30 && tt == 15 && fy >= 1080 && fy <= 1098)
                flag30 = 0;
            if (flag30) {
                /* NPC.SitDown. NPC.TML.cs 107-124. Vanilla Y-=1 then hook Y+=1. */
                int32_t dir = (fx != 0) ? 1 : -1;
                float bottom_x = (float)(px * 16 + 8 + 2 * dir);
                float bottom_y = (float)(py * 16 + 16);
                npc->ai[0] = 5.0f;
                npc->ai[1] = 900.0f
                    + (float)tr_rng_next_max(&sim->main_rand, 10800, 42013u);
                npc->direction = dir;
                npc->position.x = bottom_x - (float)(npc->width / 2);
                npc->position.y = bottom_y - (float)npc->height;
                npc->velocity.x = 0.0f;
                npc->velocity.y = 0.0f;
                npc->local_ai[3] = 0.0f;
                npc->net_update = 1;
            }
        }
    } else if (flag26 && npc->ai[0] == 1.0f && npc->velocity.y == 0.0f
               && tr_rng_next_max(&sim->main_rand, 600, 42030u) == 0
               && tr_npc_plot_tile_line_avoided(sim,
                                         npc_center_x(npc), npc->position.y,
                                         npc_center_x(npc),
                                         npc->position.y + (float)npc->height,
                                         (float)npc->width)) {
        int32_t p2x = to_tile_coord(npc_center_x(npc)
                                    + (float)(npc->direction * 10));
        int32_t p2y = to_tile_coord(npc_center_y(npc));
        int flag31 = tr_worldgen_in_world(p2x, p2y, 1, sim->world.max_tiles_x,
                                          sim->world.max_tiles_y);
        if (flag31) {
            const tr_world_t *w = &sim->ck->world;
            uint16_t tt;
            if (!tile_nactive(w, p2x, p2y))
                flag31 = 0;
            else {
                tt = tile_type_at(w, p2x, p2y);
                if (!tr_tile_sets_interactible_by_npcs((int32_t)tt))
                    flag31 = 0;
            }
        }
        if (flag31) {
            npc->ai[0] = 9.0f;
            npc->ai[1] = 40.0f
                + (float)tr_rng_next_max(&sim->main_rand, 90, 42041u);
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->net_update = 1;
        }
    }

    if (sim->world.net_mode != 1 && npc->ai[0] < 2.0f && npc->velocity.y == 0.0f
        && type == 18 && npc->breath > 0) {
        int32_t num114 = -1;
        for (i = 0; i < n; i++) {
            tr_tick_npc_t *nPC6 = &sim->npcs[i];
            float dist;
            if (!nPC6->active || !nPC6->town_npc)
                continue;
            if (nPC6->life == nPC6->life_max)
                continue;
            if (num114 != -1
                && nPC6->life_max - nPC6->life
                    <= sim->npcs[num114].life_max - sim->npcs[num114].life)
                continue;
            if (!can_hit_rects(sim, npc, nPC6))
                continue;
            dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                            npc_center_x(nPC6), npc_center_y(nPC6));
            if (dist < 500.0f)
                num114 = i;
        }
        if (num114 != -1) {
            npc->ai[0] = 13.0f;
            npc->ai[1] = 34.0f;
            npc->ai[2] = (float)num114;
            npc->local_ai[3] = 0.0f;
            npc->direction = (npc->position.x < sim->npcs[num114].position.x)
                ? 1 : -1;
            npc->net_update = 1;
        }
    }

    attack_type = tr_npc_sets_attack_type(type);
    attack_chance = tr_npc_sets_attack_average_chance(type);
    attack_time = tr_npc_sets_attack_time(type);

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 0
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42066u) == 0) {
        int32_t slot = -1;
        int rc = pick_attack_target(sim, npc, num11, num12, num13, 0, &slot);
        int flag32;
        if (rc != TR_TICK_OK)
            return rc;
        flag32 = slot != -1;
        if (flag32 && type == 633) {
            float dist = vec_dist(npc_center_x(npc), npc_center_y(npc),
                                  npc_center_x(&sim->npcs[slot]),
                                  npc_center_y(&sim->npcs[slot]));
            flag32 = dist <= 50.0f;
        }
        if (flag32) {
            npc->local_ai[2] = npc->ai[0];
            npc->ai[0] = 10.0f;
            npc->ai[1] = (float)attack_time;
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->direction = (npc->position.x < sim->npcs[slot].position.x)
                ? 1 : -1;
            npc->net_update = 1;
        }
    } else if (flag27 && npc->velocity.y == 0.0f && attack_type == 1
               && attack_chance > 0
               && tr_rng_next_max(&sim->main_rand, attack_chance * 2,
                                  42087u) == 0) {
        int32_t slot = -1;
        int rc = pick_attack_target(sim, npc, num11, num12, num13, 1, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot != -1) {
            float dx;
            float dy;
            float vx;
            float vy;
            dx = npc_center_x(&sim->npcs[slot]) - npc_center_x(npc);
            dy = npc_center_y(&sim->npcs[slot]) - npc_center_y(npc);
            vec_normalize(dx, dy, &vx, &vy);
            if (vy <= 0.5f && vy >= -0.5f) {
                npc->local_ai[2] = npc->ai[0];
                npc->ai[0] = 12.0f;
                npc->ai[1] = (float)attack_time;
                npc->ai[2] = vy;
                npc->local_ai[3] = 0.0f;
                npc->direction = (npc->position.x < sim->npcs[slot].position.x)
                    ? 1 : -1;
                npc->net_update = 1;
            }
        }
    }

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 2
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42108u) == 0) {
        int32_t slot = -1;
        int rc = pick_attack_target(sim, npc, num11, num12, num13, 1, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot != -1) {
            npc->local_ai[2] = npc->ai[0];
            npc->ai[0] = 14.0f;
            npc->ai[1] = (float)attack_time;
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->direction = (npc->position.x < sim->npcs[slot].position.x)
                ? 1 : -1;
            npc->net_update = 1;
        } else if (type == 20) {
            npc->local_ai[2] = npc->ai[0];
            npc->ai[0] = 14.0f;
            npc->ai[1] = (float)attack_time;
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->net_update = 1;
        }
    }

    if (flag27 && npc->velocity.y == 0.0f && attack_type == 3
        && attack_chance > 0
        && tr_rng_next_max(&sim->main_rand, attack_chance * 2, 42134u) == 0) {
        int32_t slot = -1;
        int rc = pick_attack_target(sim, npc, num11, num12, num13, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot != -1) {
            npc->local_ai[2] = npc->ai[0];
            npc->ai[0] = 15.0f;
            npc->ai[1] = (float)attack_time;
            npc->ai[2] = 0.0f;
            npc->local_ai[3] = 0.0f;
            npc->direction = (npc->position.x < sim->npcs[slot].position.x)
                ? 1 : -1;
            npc->net_update = 1;
        }
    }

    (void)num11;
    (void)num12;
    (void)num13;
    return TR_TICK_OK;
}
