/* Exact port of Projectile.AI_026 (ProjAIStyleID.Pet).
 * Oracle: Projectile.cs 19442-19443 case 26, body 41436-46524.
 * Census ai_styles.json projectile style=26.
 *
 * Supported types: 111 (Bunny), 112 (Penguin), 127 (Turtle light pet),
 * 175 (Baby Eater). Other census types fail closed. Dust.NewDust
 * screen-culls before RNG; PlaySound and Lighting.AddLight are skipped
 * under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style26_types[] = { 111, 112, 127, 175, 210, 313, 314, 319, 324, 334,
                                           353, 499, 765, 816, 821, 854, 858, 960, 1003,
                                           /* Self-contained flying blocks. */
                                           197, 198, 380, 774, 815, 817, 886, 892, 894,
                                           901, 211, 199, 885, 889,
                                           /* Minions: pygmies, Baby Slime, spiders. */
                                           191, 192, 193, 194, 266, 390, 391, 392,
                                           /* Walker pets, batch 1. */
                                           200, 208, 209, 236, 268, 269, 398,
                                           /* Walker pets, batch 2. */
                                           825, 884, 890, 900, 958, 994, 998, 1004,
                                           /* Walker pets, batch 3. */
                                           859, 860, 891, 897, 899,
                                           /* Walker pets, batch 4. */
                                           875, 881, 934, 956, 959 };

int tr_projectile_style26_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style26_types) / sizeof(k_style26_types[0]); i++) {
        if (k_style26_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_026 Projectile.cs %d", line);
}

static tr_tick_player_t *owner_player(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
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

/* WorldGen.SolidTile noDoors=false. Catch OOB / null as false. */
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

/* WorldGen.SolidTileAllowBottomSlope. WorldGen.cs 52208. */
static int wg_solid_allow_bottom(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t type;
    int32_t slope;
    if (!tile_in(w, x, y))
        return 0;
    if (!tile_active(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (!main_tile_solid(sim, type) && !main_tile_solid_top(sim, type))
        return 0;
    slope = tile_slope(w, x, y);
    if (slope == 1 || slope == 2)
        return 0;
    if (tile_half(w, x, y))
        return 0;
    if (tile_actuated(w, x, y))
        return 0;
    return 1;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx, ry, rw, rh, vx, vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static int dust_dummy_slot(tr_tick_sim_t *sim, tr_ck_value_t **slot_out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

    if (slot_out)
        *slot_out = NULL;
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "dust dummy has no checkpoint");
    sec = &sim->ck->bin_section[3];
    arr = NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.dust") == 0) {
            arr = &sec->fields[i].value;
            break;
        }
    }
    if (!arr)
        return TR_TICK_OK;
    if (arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for NewDust dummy Dust.cs 165");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *slot_out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_dummy_nogravity_vel(tr_tick_sim_t *sim, float vx_mul, float vy_mul,
                                    float vy_add, int set_nogravity,
                                    int set_no_light)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *v;
    int rc;

    slot = NULL;
    rc = dust_dummy_slot(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (!slot)
        return TR_TICK_OK;
    if (vx_mul != 1.0f || vy_mul != 1.0f || vy_add != 0.0f) {
        v = ck_obj_field(slot, "velocity");
        if (!v || v->kind != TR_CK_KIND_VEC2)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity");
        v->u.vec2.x *= vx_mul;
        v->u.vec2.y = v->u.vec2.y * vy_mul + vy_add;
    }
    if (set_nogravity) {
        v = ck_obj_field(slot, "noGravity");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity");
        v->b = 1;
    }
    if (set_no_light) {
        v = ck_obj_field(slot, "noLightEmittence");
        if (!v || v->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLightEmittence");
        v->b = 1;
    }
    return TR_TICK_OK;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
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

static int ai_175(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                  tr_tick_player_t *pl)
{
    float num9;
    int32_t num10;
    float vector_x;
    float vector_y;
    float num11;
    float num12;
    float num13;
    float num14;
    float num15;
    int num16;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int i;
    int rc;

    /* Projectile.cs 42047-42147. */
    num9 = 0.1f;
    proj->tile_collide = 0;
    num10 = 300;
    vector_x = proj->position.x + (float)proj->width * 0.5f;
    vector_y = proj->position.y + (float)proj->height * 0.5f;
    num11 = pl->position.x + (float)(pl->width / 2) - vector_x;
    num12 = pl->position.y + (float)(pl->height / 2) - vector_y;
    if (proj->type == 127)
        num12 = pl->position.y - vector_y;
    num13 = (float)sqrt((double)(num11 * num11 + num12 * num12));
    num14 = 7.0f;
    num15 = 2000.0f;
    num16 = num13 > num15;
    fill_ctx(sim, &ctx);
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    if (num13 < (float)num10 && pl->velocity.y == 0.0f
        && proj->position.y + (float)proj->height
           <= pl->position.y + (float)pl->height
        && !tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)) {
        proj->ai[0] = 0.0f;
        if (proj->velocity.y < -6.0f)
            proj->velocity.y = -6.0f;
    }
    if (num13 < 150.0f) {
        if (fabsf(proj->velocity.x) > 2.0f || fabsf(proj->velocity.y) > 2.0f) {
            proj->velocity.x *= 0.99f;
            proj->velocity.y *= 0.99f;
        }
        num9 = 0.01f;
        if (num11 < -2.0f)
            num11 = -2.0f;
        if (num11 > 2.0f)
            num11 = 2.0f;
        if (num12 < -2.0f)
            num12 = -2.0f;
        if (num12 > 2.0f)
            num12 = 2.0f;
    } else {
        if (num13 > 300.0f)
            num9 = 0.2f;
        num13 = num14 / num13;
        num11 *= num13;
        num12 *= num13;
    }
    if (num16) {
        for (i = 0; i < 12; i++) {
            float speed_x = 1.0f - rng_next_float(sim, 42096u) * 2.0f;
            float speed_y = 1.0f - rng_next_float(sim, 42097u) * 2.0f;
            tr_tick_vec2_t dpos;
            (void)speed_x;
            (void)speed_y;
            dpos = proj->position;
            if (dust_on_screen(sim, dpos)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Dust.NewDust on-screen Projectile.cs 42098");
            }
            rc = dust_dummy_nogravity_vel(sim, 1.0f, 1.0f, 0.0f, 1, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->position.x = pl->position.x + (float)pl->width * 0.5f
            - (float)proj->width * 0.5f;
        proj->position.y = pl->position.y + (float)pl->height * 0.5f
            - (float)proj->height * 0.5f;
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        if (sim->world.my_player == proj->owner)
            proj->net_update = 1;
    }
    if (fabsf(num11) > fabsf(num12) || num9 == 0.05f) {
        if (proj->velocity.x < num11) {
            proj->velocity.x += num9;
            if (num9 > 0.05f && proj->velocity.x < 0.0f)
                proj->velocity.x += num9;
        }
        if (proj->velocity.x > num11) {
            proj->velocity.x -= num9;
            if (num9 > 0.05f && proj->velocity.x > 0.0f)
                proj->velocity.x -= num9;
        }
    }
    if (fabsf(num11) <= fabsf(num12) || num9 == 0.05f) {
        if (proj->velocity.y < num12) {
            proj->velocity.y += num9;
            if (num9 > 0.05f && proj->velocity.y < 0.0f)
                proj->velocity.y += num9;
        }
        if (proj->velocity.y > num12) {
            proj->velocity.y -= num9;
            if (num9 > 0.05f && proj->velocity.y > 0.0f)
                proj->velocity.y -= num9;
        }
    }
    proj->rotation = (float)atan2((double)proj->velocity.y,
                                  (double)proj->velocity.x)
        - 1.57f;
    proj->frame_counter++;
    if (proj->frame_counter > 6) {
        proj->frame++;
        proj->frame_counter = 0;
    }
    if (proj->frame > 1)
        proj->frame = 0;
    return TR_TICK_OK;
}

/* Projectile.Chester_IsAnyPlayerTrackingThisProjectile Projectile.cs 46526:
 * any active player whose piggyBankProjTracker index is this whoAmI. */
static int chester_tracked(const tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    int32_t i;
    int32_t me = (int32_t)(proj - sim->projectiles);
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active && sim->piggy_tracker_index[i] == me)
            return 1;
    }
    return 0;
}

static int is_type(int32_t t, const int32_t *list, size_t n)
{
    size_t k;
    for (k = 0; k < n; k++)
        if (list[k] == t)
            return 1;
    return 0;
}

#define IS_PYGMY(t) ((t) >= 191 && (t) <= 194)
#define IS_SPIDER(t) ((t) >= 390 && (t) <= 392)
#define IS_MINION26(t) (IS_PYGMY(t) || (t) == 266 || IS_SPIDER(t))
#define IN(t, ...) is_type((t), (const int32_t[]){__VA_ARGS__}, \
                           sizeof((const int32_t[]){__VA_ARGS__}) / sizeof(int32_t))

static float vlen(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

static void vnorm(float *x, float *y)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)(*x * *x + *y * *y));
    *x *= inv;
    *y *= inv;
}

static float to_rotation(float x, float y)
{
    return (float)atan2((double)y, (double)x);
}

static int pet_dust(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                    float sx, float sy, int32_t alpha, float scale, int32_t *slot)
{
    *slot = 6000;
    return tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, 0, 0, 0, 0, scale, slot);
}

static tr_ck_value_t *gore_obj(tr_tick_sim_t *sim, int32_t slot)
{
    tr_ck_section_t *sec = &sim->ck->bin_section[3];
    int32_t i;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, "Main.gore") == 0) {
            tr_ck_value_t *a = &sec->fields[i].value;
            if (a->kind == TR_CK_KIND_ARRAY && slot >= 0 && slot < a->n)
                return &a->u.seq.items[slot];
            return NULL;
        }
    }
    return NULL;
}

static int fly_frames(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs AI_026 flying frame / rotation chain, Projectile.cs 43241-43914. */
    int32_t t = proj->type;
    int rc;

    if (IS_SPIDER(t)) {
        /* Projectile.cs 43626-43654. */
        const tr_world_t *w = &sim->ck->world;
        int32_t num98 = (int32_t)((proj->position.x + (float)(proj->width / 2)) / 16.0f);
        int32_t num99 = (int32_t)((proj->position.y + (float)(proj->height / 2)) / 16.0f);

        if (!tile_in(w, num98, num99))
            return fail_line(sim, 43629);
        if (w->wall_type[tr_tile_id(w, num98, num99)] > 0) {
            proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y)
                + (float)3.14159265358979323846 / 2.0f;
            proj->frame_counter += (int32_t)(fabsf(proj->velocity.x) + fabsf(proj->velocity.y));
            if (proj->frame_counter > 5) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 7)
                proj->frame = 4;
            if (proj->frame < 4)
                proj->frame = 7;
        } else {
            proj->frame_counter++;
            if (proj->frame_counter > 2) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 8 || proj->frame > 10)
                proj->frame = 8;
            proj->rotation = proj->velocity.x * 0.1f;
        }
        return TR_TICK_OK;
    }
    if (t == 881 || t == 934) {
        /* Projectile.cs 43381-43401. */
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (proj->frame < 6 || proj->frame > 11) {
            rc = tr_npc_gore_new(sim, proj->position.x + (float)(proj->width / 2),
                                     proj->position.y, proj->velocity.x * 0.5f,
                                     proj->velocity.y * 0.5f, t == 934 ? 1261 : 1226, 1.0f, NULL);

            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->frame_counter++;
        if (proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 6 || proj->frame > 11)
            proj->frame = 6;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy) + (float)3.14159265358979323846 / 2.0f;
        return TR_TICK_OK;
    }
    if (t == 875) {
        /* Projectile.cs 43402-43414. */
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 7 || proj->frame > 10)
            proj->frame = 7;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy)
            + (proj->sprite_direction == -1 ? 0.0f : (float)3.14159265358979323846);
        return TR_TICK_OK;
    }
    if (t == 959) {
        /* Projectile.cs 43537-43555. */
        float r, sx = proj->velocity.x, sy = proj->velocity.y, num97;

        proj->sprite_direction = -1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = 1;
        proj->frame = 11;
        proj->frame_counter = 0;
        r = proj->velocity.x * 0.025f;
        proj->rotation = r > 0.4f ? 0.4f : (r < -0.4f ? -0.4f : r);
        /* velocity.SafeNormalize(Vector2.UnitX), dotted with (0, -1). */
        if (sx == 0.0f && sy == 0.0f) {
            sx = 1.0f;
            sy = 0.0f;
        } else {
            vnorm(&sx, &sy);
        }
        num97 = sx * 0.0f + sy * -1.0f;
        if (num97 > 0.0f && rng_next_float(sim, 43543u) < 0.3f + num97 * 0.3f) {
            int32_t ds = 6000;
            float dvx, dvy, px, py, nx, ny;
            rc = pet_dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, 16,
                              proj->velocity.x * 0.7f, proj->velocity.y * 1.2f, 150, 0.6f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
            if (rc != TR_TICK_OK)
                return rc;
            dvx = proj->velocity.x * 0.3f;
            nx = rng_next_float(sim, 43548u) * 2.0f - 1.0f;
            ny = rng_next_float(sim, 43548u) * 2.0f - 1.0f;
            px = proj->position.x + (float)(proj->width / 2) + 0.0f + nx * 30.0f;
            py = proj->position.y + -10.0f + ny * 10.0f;
            dvx *= 0.7f;
            dvy *= 0.7f;
            px += dvx * 2.0f;
            py += dvy * 2.0f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 899 || t == 897 || t == 891) {
        /* Projectile.cs 43277-43338. */
        int32_t lo = t == 899 ? 10 : (t == 897 ? 8 : 9);
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (t == 899) {
            proj->sprite_direction = -1;
            if (proj->velocity.x > 0.0f)
                proj->sprite_direction = 1;
        } else {
            proj->sprite_direction = 1;
        }
        proj->frame_counter++;
        if (proj->frame < lo) {
            proj->frame = lo;
            proj->frame_counter = 0;
        }
        if (proj->frame_counter > 3) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= tr_proj_sets_main_proj_frames(t))
                proj->frame = lo;
        }
        vnorm(&vx, &vy);
        if (t == 899) {
            proj->rotation = to_rotation(vx, vy);
            if (proj->velocity.x < 0.0f)
                proj->rotation += (float)3.14159265358979323846;
        } else {
            proj->rotation = to_rotation(vx, vy) + (float)3.14159265358979323846 / 2.0f;
        }
        return TR_TICK_OK;
    }
    if (t == 859) {
        /* Projectile.cs 43455-43465. */
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 18 || proj->frame > 23)
            proj->frame = 18;
        proj->rotation = proj->velocity.x * 0.025f;
        return TR_TICK_OK;
    }
    if (t == 860) {
        /* Projectile.cs 43466-43481. */
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (proj->frame < 6) {
            proj->frame = 8;
            proj->frame_counter = 0;
        }
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 13)
            proj->frame = 6;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy) + (float)3.14159265358979323846 / 2.0f;
        return TR_TICK_OK;
    }
    if (IN(t, 900, 890, 884)) {
        /* Projectile.cs 43257-43276 (900), 43339-43358 (890), 43359-43380 (884). */
        int32_t lo = t == 900 ? 10 : 9;

        proj->sprite_direction = -1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = 1;
        proj->frame_counter++;
        if (proj->frame < lo) {
            proj->frame = lo;
            proj->frame_counter = 0;
        }
        if (proj->frame_counter > 3) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= tr_proj_sets_main_proj_frames(t))
                proj->frame = lo;
        }
        if (t == 900) {
            proj->rotation = proj->velocity.x * 0.125f;
        } else if (t == 890) {
            proj->rotation = proj->velocity.x * 0.025f;
        } else {
            float vx = proj->velocity.x, vy = proj->velocity.y;

            vnorm(&vx, &vy);
            proj->rotation = to_rotation(vx, vy) + (float)3.14159265358979323846 / 2.0f;
        }
        return TR_TICK_OK;
    }
    if (t == 825) {
        /* Projectile.cs 43415-43424. */
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 21 || proj->frame > 25)
            proj->frame = 21;
        proj->rotation = proj->velocity.x * 0.025f;
        return TR_TICK_OK;
    }
    if (t == 958) {
        /* Projectile.cs 43506-43525. */
        float r;

        proj->sprite_direction = -1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = 1;
        if (proj->frame < 13) {
            proj->frame = 13;
            proj->frame_counter = 0;
        }
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 16)
            proj->frame = 13;
        r = proj->velocity.x * 0.025f;
        proj->rotation = r > 0.4f ? 0.4f : (r < -0.4f ? -0.4f : r);
        return TR_TICK_OK;
    }
    if (t == 994 || t == 998) {
        /* Projectile.cs 43556-43571 (994), 43572-43587 (998). */
        float r;
        int32_t lim = t == 994 ? 5 : 4, lo = t == 994 ? 13 : 6, hi = t == 994 ? 15 : 9;

        if (t == 994) {
            proj->sprite_direction = -1;
            if (proj->velocity.x > 0.0f)
                proj->sprite_direction = 1;
        } else {
            proj->sprite_direction = 1;
            if (proj->velocity.x > 0.0f)
                proj->sprite_direction = -1;
        }
        proj->frame_counter++;
        if (proj->frame_counter > lim) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < lo || proj->frame > hi)
            proj->frame = lo;
        r = proj->velocity.x * 0.025f;
        proj->rotation = r > 0.4f ? 0.4f : (r < -0.4f ? -0.4f : r);
        return TR_TICK_OK;
    }
    if (t == 1004) {
        /* Projectile.cs 43604-43618. */
        float r;

        proj->sprite_direction = 1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = -1;
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 10 || proj->frame > 14)
            proj->frame = 10;
        r = proj->velocity.x * 0.025f;
        proj->rotation = r > 0.35f ? 0.35f : (r < -0.35f ? -0.35f : r);
        return TR_TICK_OK;
    }
    if (t == 269) {
        /* Projectile.cs 43692-43709. */
        if (proj->frame == 6) {
            proj->frame_counter = 0;
        } else if (proj->frame < 4 || proj->frame > 6) {
            proj->frame_counter = 0;
            proj->frame = 4;
        } else {
            proj->frame_counter++;
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
        }
        proj->rotation = proj->velocity.x * 0.05f;
        return TR_TICK_OK;
    }
    if (t == 268) {
        /* Projectile.cs 43750-43761. */
        proj->frame_counter++;
        if (proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 6 || proj->frame > 7)
            proj->frame = 6;
        proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y) + 1.58f;
        return TR_TICK_OK;
    }
    if (t == 200) {
        /* Projectile.cs 43762-43773. */
        proj->frame_counter += 3;
        if (proj->frame_counter > 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame <= 5 || proj->frame > 9)
            proj->frame = 6;
        proj->rotation = proj->velocity.x * 0.1f;
        return TR_TICK_OK;
    }
    if (t == 208) {
        /* Projectile.cs 43774-43787. */
        proj->rotation = proj->velocity.x * 0.075f;
        proj->frame_counter++;
        if (proj->frame_counter > 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 4)
            proj->frame = 1;
        if (proj->frame < 1)
            proj->frame = 1;
        return TR_TICK_OK;
    }
    if (t == 236) {
        /* Projectile.cs 43788-43805. */
        proj->rotation = proj->velocity.y * 0.05f * (float)proj->direction;
        if (proj->velocity.y < 0.0f)
            proj->frame_counter += 2;
        else
            proj->frame_counter++;
        if (proj->frame_counter >= 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 12)
            proj->frame = 9;
        if (proj->frame < 9)
            proj->frame = 9;
        return TR_TICK_OK;
    }
    if (t == 398) {
        /* Projectile.cs 43891-43907. */
        if ((double)proj->velocity.x > 0.5)
            proj->sprite_direction = 1;
        else if ((double)proj->velocity.x < -0.5)
            proj->sprite_direction = -1;
        proj->frame_counter++;
        if (proj->frame_counter > 1) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 6 || proj->frame > 9)
            proj->frame = 6;
        proj->rotation = proj->velocity.x * 0.1f;
        return TR_TICK_OK;
    }
    if (t == 266) {
        /* Projectile.cs 43710-43720. */
        proj->frame_counter++;
        if (proj->frame_counter > 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 2 || proj->frame > 5)
            proj->frame = 2;
        proj->rotation = proj->velocity.x * 0.1f;
        return TR_TICK_OK;
    }
    if (t == 112) {
        proj->frame_counter++;
        if (proj->frame < 3) {
            proj->frame = 3;
            proj->frame_counter = 0;
        }
        if (proj->frame_counter > 3) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->frame >= sim->world.proj_frames[t])
                proj->frame = 3;
        }
        proj->rotation = proj->velocity.x * 0.125f;
    } else if (t == 854) {
        float vx = proj->velocity.x, vy = proj->velocity.y;
        if (proj->frame < 13) {
            rc = tr_npc_gore_new(sim, proj->position.x + (float)(proj->width / 2), proj->position.y,
                                 proj->velocity.x * 0.5f, proj->velocity.y * 0.5f, 1269, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 13 || proj->frame > 18)
            proj->frame = 13;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy) + 1.5707964f;
    } else if (t == 858) {
        float vx = proj->velocity.x, vy = proj->velocity.y;
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 10 || proj->frame > 13)
            proj->frame = 10;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy) + ((proj->sprite_direction == -1) ? 0.0f : 3.1415927f);
    } else if (t == 816 || t == 821) {
        int32_t lo = t == 816 ? 11 : 19, hi = t == 816 ? 16 : 22;
        if (++proj->frame_counter > 4) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < lo || proj->frame > hi)
            proj->frame = lo;
        proj->rotation = proj->velocity.x * 0.025f;
    } else if (t == 960) {
        float vx = proj->velocity.x, vy = proj->velocity.y;
        proj->sprite_direction = -1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = 1;
        proj->frame = 4;
        proj->frame_counter = 0;
        vnorm(&vx, &vy);
        proj->rotation = to_rotation(vx, vy) + 1.5707964f;
    } else if (t == 1003) {
        float r;
        proj->sprite_direction = 1;
        if (proj->velocity.x > 0.0f)
            proj->sprite_direction = -1;
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 12 || proj->frame > 15)
            proj->frame = 12;
        r = proj->velocity.x * 0.025f;
        proj->rotation = r > 0.35f ? 0.35f : (r < -0.35f ? -0.35f : r);
    } else if (t == 334 || t == 353) {
        int32_t lim = t == 334 ? 1 : 6;
        int32_t lo = t == 334 ? 7 : 10, hi = t == 334 ? 10 : 13;
        proj->frame_counter++;
        if (proj->frame_counter > lim) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < lo || proj->frame > hi)
            proj->frame = lo;
        proj->rotation = proj->velocity.x * (t == 334 ? 0.1f : 0.05f);
    } else if (t == 127) {
        proj->frame_counter += 3;
        if (proj->frame_counter > 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame <= 5 || proj->frame > 15)
            proj->frame = 6;
        proj->rotation = proj->velocity.x * 0.1f;
    } else if (t == 324) {
        int32_t k;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        proj->frame_counter++;
        if (proj->frame_counter > 1) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 6 || proj->frame > 9)
            proj->frame = 6;
        proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y) + 1.58f;
        if (sim->client.on) {
            rc = tr_light_add(sim, (int32_t)cx / 16, (int32_t)cy / 16, 0.9f, 0.6f, 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 2; k++) {
            int32_t ds;
            rc = pet_dust(sim, cx - 4.0f - proj->velocity.x * 0.0f, cy - 4.0f - proj->velocity.y * 0.0f,
                          8, 8, 6, 0.0f, 0.0f, 100, 1.0f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            (void)tr_npc_dust_set_f32(sim, ds, "scale",
                                      tr_npc_dust_get_scale(sim, ds)
                                          * (1.8f + (float)tr_rng_next_max(&sim->main_rand, 10, 43890u) * 0.1f));
            (void)tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (k == 1)
                (void)tr_npc_dust_add_position(sim, ds, -(proj->velocity.x * 0.5f),
                                               -(proj->velocity.y * 0.5f));
            (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            rc = pet_dust(sim, cx - 4.0f - proj->velocity.x * 0.0f, cy - 4.0f - proj->velocity.y * 0.0f,
                          8, 8, 31, 0.0f, 0.0f, 100, 0.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            (void)tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                      1.0f + (float)tr_rng_next_max(&sim->main_rand, 5, 43896u) * 0.1f);
            (void)tr_npc_dust_scale_velocity(sim, ds, 0.05f, 0.05f);
            if (k == 1)
                (void)tr_npc_dust_add_position(sim, ds, -(proj->velocity.x * 0.5f),
                                               -(proj->velocity.y * 0.5f));
        }
    } else if (t == 499) {
        proj->rotation = proj->velocity.y * 0.05f * (float)proj->direction;
        if (proj->velocity.y < 0.0f)
            proj->frame_counter += 2;
        else
            proj->frame_counter++;
        if (proj->frame_counter >= 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 12)
            proj->frame = 8;
        if (proj->frame < 8)
            proj->frame = 8;
    } else if (t == 765) {
        proj->rotation = proj->velocity.y * 0.05f * (float)proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter >= 8) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 10)
            proj->frame = 8;
        if (proj->frame < 6)
            proj->frame = 6;
    } else if (t == 314 || t == 319 || t == 210) {
        int32_t hi = t == 314 ? 12 : (t == 319 ? 10 : 11);
        int32_t lo = t == 319 ? 6 : 7;
        int32_t lim = t == 314 ? 3 : 6;
        if (t == 319)
            proj->rotation = proj->velocity.x * 0.05f;
        else
            proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y) + 1.58f;
        if (t == 210)
            proj->frame_counter += 3;
        else
            proj->frame_counter++;
        if (t == 210 ? proj->frame_counter > lim : proj->frame_counter >= lim) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > hi)
            proj->frame = lo;
        if (proj->frame < lo)
            proj->frame = lo;
    } else if (t == 313) {
        proj->position.y += (float)proj->height;
        proj->height = 54;
        proj->position.y -= (float)proj->height;
        proj->position.x += (float)(proj->width / 2);
        proj->width = 54;
        proj->position.x -= (float)(proj->width / 2);
        proj->rotation += proj->velocity.x * 0.01f;
        proj->frame_counter = 0;
        proj->frame = 11;
    } else if (proj->sprite_direction == -1) {
        proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y);
    } else {
        proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y) + 3.14f;
    }
    return TR_TICK_OK;
}

static int fly_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs AI_026 flying dust, Projectile.cs 43915-43991. */
    int32_t t = proj->type;
    int32_t ds;
    int rc;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);

    if (IS_PYGMY(t)
        || IN(t, 499, 765, 816, 821, 825, 859, 881, 884, 890, 891, 900, 934, 958, 959, 960, 994,
              998, 1003, 1004))
        return TR_TICK_OK;
    if (t == 875) {
        /* Projectile.cs 43936-43944. */
        if (tr_rng_next_max(&sim->main_rand, 3, 43937u) == 0) {
            float gx = cx + (-10.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 20, 43938u) * 0.5f);
            float gy = cy + (-10.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 20, 43938u) * 0.5f);
            float gs = 0.5f + rng_next_float(sim, 43938u) * 1.0f;
            float ang, v9x, v9y;

            rc = tr_npc_gore_new_perfect(sim, gx, gy, proj->velocity.x * 0.1f,
                                         proj->velocity.y * 0.1f, 1225, gs);
            if (rc != TR_TICK_OK)
                return rc;
            ang = 0.0f + (float)3.14159265358979323846 * 2.0f * rng_next_float(sim, 43939u);
            v9x = (float)cos((double)ang) * 2.0f + proj->velocity.x * -0.5f;
            v9y = (float)sin((double)ang) * 2.0f + proj->velocity.y * -0.5f;
            v9x *= 0.5f;
            v9y *= 0.5f;
            rc = pet_dust(sim, cx - proj->velocity.x * 1.5f - 7.0f, cy - proj->velocity.y * 1.5f - 7.0f,
                          15, 15, 226, v9x, v9y, 0, 0.65f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (t == 899 || t == 897) {
        /* Projectile.cs 43916-43934. */
        int32_t dt = 6;
        float x, y, vx, vy;

        if (tr_rng_next_max(&sim->main_rand, 4, 43918u) == 0)
            dt = 31;
        x = cx + -8.0f - proj->velocity.x * 0.25f;
        y = cy + (t == 897 ? -8.0f : 0.0f) - proj->velocity.y * 0.25f;
        rc = pet_dust(sim, x, y, 15, 15, dt, (0.0f - proj->velocity.x) * 0.5f,
                      proj->velocity.y * 0.5f, 0, 1.3f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.2f, vy * 0.2f - 0.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return rc;
    }
    if (t == 860) {
        /* Projectile.cs 43945-43951. */
        float vx, vy, ax, ay;

        rc = pet_dust(sim, cx - 4.0f + proj->velocity.x, cy - 4.0f + proj->velocity.y, 8, 8, 27,
                      (0.0f - proj->velocity.x) * 0.5f, proj->velocity.y * 0.5f, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        vx *= 0.2f;
        vy = vy * 0.2f - 0.2f;
        ax = (float)tr_rng_next_range(&sim->main_rand, -10, 10, 43948u) * 0.4f;
        ay = (float)tr_rng_next_range(&sim->main_rand, -10, 10, 43948u) * 0.4f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx + ax * 0.5f, vy + ay * 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return rc;
    }
    if (t == 858 || t == 112) {
        int32_t dt = 6;
        float x, y;
        if (tr_rng_next_max(&sim->main_rand, 4, 43950u) == 0)
            dt = 31;
        if (t == 858) {
            x = cx - 4.0f - proj->velocity.x;
            y = cy - 4.0f - proj->velocity.y;
        } else {
            float ox = (float)(12 * proj->sprite_direction), oy = 4.0f;
            float c = (float)cos((double)proj->rotation), sn = (float)sin((double)proj->rotation);
            x = cx + (ox * c - oy * sn) + -5.0f;
            y = cy + (ox * sn + oy * c) + -5.0f;
        }
        rc = pet_dust(sim, x, y, 10, 10, dt, (0.0f - proj->velocity.x) * 0.5f,
                      proj->velocity.y * 0.5f, 0, 1.3f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        {
            float vx, vy;
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            (void)tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.2f, vy * 0.2f - 0.2f);
        }
        (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return TR_TICK_OK;
    }
    if (t == 854) {
        if (tr_rng_next_max(&sim->main_rand, 6, 43980u) == 0) {
            int32_t i2 = (int32_t)(cx / 16.0f);
            int32_t j2 = (int32_t)(cy / 16.0f);
            const tr_world_t *w = &sim->ck->world;
            int solid = wg_solid_tile(sim, i2, j2 + 1);
            int32_t liq = tile_in(w, i2, j2 + 1) ? (int32_t)w->liquid[tr_tile_id(w, i2, j2 + 1)].amount : 0;
            if (!solid && liq == 0) {
                float gx = cx + (float)tr_rng_next_range(&sim->main_rand, -30, 30, 43984u) * 0.5f;
                float gy = cy + (float)tr_rng_next_range(&sim->main_rand, -30, 30, 43984u) * 0.5f;
                int32_t gslot = 600;
                tr_ck_value_t *g;
                rc = tr_npc_gore_new_perfect_slot(sim, gx, gy, proj->velocity.x * -0.2f,
                                                  proj->velocity.y * -0.2f, 910, 1.0f, &gslot);
                if (rc != TR_TICK_OK)
                    return rc;
                g = gore_obj(sim, gslot);
                if (g) {
                    tr_ck_value_t *fr = ck_obj_field(g, "Frame");
                    tr_ck_value_t *cc = ck_obj_field(fr, "CurrentColumn");
                    tr_ck_value_t *tl = ck_obj_field(g, "timeLeft");
                    if (!cc || !tl)
                        return fail_line(sim, 43987);
                    cc->u8v = 0;
                    if (tl->kind == TR_CK_KIND_I32)
                        tl->u.i32 = 1;
                }
            }
        }
        return TR_TICK_OK;
    }
    if (IN(t, 127, 210, 313, 314, 319, 324, 334, 353, 266, 398, 200, 208, 236, 268, 269)
        || IS_SPIDER(t))
        return TR_TICK_OK;
    /* Default trail dust (types 111). */
    rc = pet_dust(sim, cx - 4.0f - proj->velocity.x, cy - 4.0f - proj->velocity.y, 8, 8, 16,
                  (0.0f - proj->velocity.x) * 0.5f, proj->velocity.y * 0.5f, 50, 1.7f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    (void)tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    (void)tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return TR_TICK_OK;
}

static int npc_chaseable(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
    if (npc->active && npc->chaseable && npc->life_max > 5 && !npc->dont_take_damage
        && !npc->friendly)
        return !npc->immortal ? 1 : 0;
    return 0;
}

static int proj_can_hit_npc(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            const tr_tick_npc_t *npc)
{
    /* Collision.CanHit(position, width, height, npc.position, npc.width, npc.height). */
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, proj->position.x, proj->position.y, proj->width,
                                proj->height, npc->position.x, npc->position.y, npc->width,
                                npc->height);
}

static const tr_tick_npc_t *owner_minion_target(const tr_tick_sim_t *sim,
                                                const tr_tick_player_t *pl)
{
    /* Projectile.OwnerMinionAttackTargetNPC => Player.MinionAttackTargetNPC. */
    int32_t i = pl->minion_attack_target_npc;

    if (i >= 0 && i < sim->npc_count && i < 200)
        return &sim->npcs[i];
    return NULL;
}

static int bernie_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Bernie's fade dust. Projectile.cs 43039-43043 and 44555-44559. */
    int32_t ds = 6000;
    float dvx, dvy;
    int rc = pet_dust(sim, proj->position.x, proj->position.y, proj->width, proj->height, 6,
                      proj->velocity.x, proj->velocity.y, 0, 1.2f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
    if (rc != TR_TICK_OK)
        return rc;
    dvx += rng_next_float(sim, 44556u) - 0.5f;
    dvy += (rng_next_float(sim, 44557u) + 0.5f) * -1.0f;
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
    if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 3, 44558u) != 0)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    return rc;
}

static int fly_mode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Projectile.cs AI_026 ai[0] != 0 && !flag7 (flying), Projectile.cs 43051-43992. */
    int32_t t = proj->type;
    float num83 = 0.2f;
    int32_t num84 = 200;
    float vx8, vy8, num85, num91, num92, num93, num94, num95;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int rc;
    int group = IS_PYGMY(t)
        || IN(t, 816, 821, 825, 854, 858, 859, 860, 956, 958, 959, 960, 994, 998, 1003, 1004);

    if (t == 127)
        num84 = 100;
    if (IS_PYGMY(t) || IN(t, 816, 821, 825, 854, 858, 859, 860)) {
        num83 = 0.5f;
        num84 = 100;
    }
    if (t == 875) {
        num83 = 2.0f;
        num84 = 100;
    }
    proj->tile_collide = 0;
    vx8 = proj->position.x + (float)proj->width * 0.5f;
    vy8 = proj->position.y + (float)proj->height * 0.5f;
    num85 = pl->position.x + (float)(pl->width / 2) - vx8;
    if (IS_MINION26(t)) {
        /* Projectile.cs 43070-43100: head for the first chaseable NPC near
         * the owner; land when it is in line of sight. */
        float num86 = 700.0f;
        int flag12 = 0;
        int32_t num87 = -1, num88;
        float ppx = pl->position.x + (float)(pl->width / 2);
        float ppy = pl->position.y + (float)(pl->height / 2);

        num85 -= (float)(40 * pl->direction);
        if (IS_PYGMY(t))
            num86 += 100.0f;
        for (num88 = 0; num88 < 200 && num88 < sim->npc_count; num88++) {
            const tr_tick_npc_t *n = &sim->npcs[num88];
            float num89, num90;

            if (!npc_chaseable(n))
                continue;
            num89 = n->position.x + (float)(n->width / 2);
            num90 = n->position.y + (float)(n->height / 2);
            if (fabsf(ppx - num89) + fabsf(ppy - num90) < num86) {
                if (proj_can_hit_npc(sim, proj, n))
                    num87 = num88;
                flag12 = 1;
                break;
            }
        }
        if (!flag12)
            num85 -= (float)(40 * proj->minion_pos * pl->direction);
        if (flag12 && num87 >= 0)
            proj->ai[0] = 0.0f;
    }
    num91 = pl->position.y + (float)(pl->height / 2) - vy8;
    if (t == 127)
        num91 = pl->position.y - vy8;
    num92 = vlen(num85, num91);
    num93 = num92;
    num94 = 10.0f;
    num95 = num92;
    if (t == 111)
        num94 = 11.0f;
    if (t == 127)
        num94 = 9.0f;
    if (t == 875) {
        num83 = 1.8f;
        num94 = 16.0f;
    }
    if (t == 324)
        num94 = 20.0f;
    if (group) {
        num83 = 0.4f;
        num94 = 12.0f;
        if (IS_PYGMY(t))
            num83 = 0.8f;
        if (num94 < fabsf(pl->velocity.x) + fabsf(pl->velocity.y))
            num94 = fabsf(pl->velocity.x) + fabsf(pl->velocity.y);
    }
    if (t == 208 && fabsf(pl->velocity.x) + fabsf(pl->velocity.y) > 4.0f)
        num84 = -1; /* Projectile.cs 43132 */
    fill_ctx(sim, &ctx);
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    if (num92 < (float)num84 && pl->velocity.y == 0.0f
        && proj->position.y + (float)proj->height <= pl->position.y + (float)pl->height
        && !tr_collision_solid_collision(&ctx, pos, proj->width, proj->height)) {
        proj->ai[0] = 0.0f;
        if (proj->velocity.y < -6.0f)
            proj->velocity.y = -6.0f;
    }
    if (num92 < 60.0f) {
        num85 = proj->velocity.x;
        num91 = proj->velocity.y;
    } else {
        num92 = num94 / num92;
        num85 *= num92;
        num91 *= num92;
    }
    if (t == 324) {
        float sp = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
        if (num95 > 1000.0f) {
            if ((double)sp < (double)num94 - 1.25) {
                proj->velocity.x *= 1.025f;
                proj->velocity.y *= 1.025f;
            }
            sp = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
            if ((double)sp > (double)num94 + 1.25) {
                proj->velocity.x *= 0.975f;
                proj->velocity.y *= 0.975f;
            }
        } else if (num95 > 600.0f) {
            if (sp < num94 - 1.0f) {
                proj->velocity.x *= 1.05f;
                proj->velocity.y *= 1.05f;
            }
            sp = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
            if (sp > num94 + 1.0f) {
                proj->velocity.x *= 0.95f;
                proj->velocity.y *= 0.95f;
            }
        } else if (num95 > 400.0f) {
            if ((double)sp < (double)num94 - 0.5) {
                proj->velocity.x *= 1.075f;
                proj->velocity.y *= 1.075f;
            }
            sp = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
            if ((double)sp > (double)num94 + 0.5) {
                proj->velocity.x *= 0.925f;
                proj->velocity.y *= 0.925f;
            }
        } else {
            if ((double)sp < (double)num94 - 0.25) {
                proj->velocity.x *= 1.1f;
                proj->velocity.y *= 1.1f;
            }
            sp = fabsf(proj->velocity.x) + fabsf(proj->velocity.y);
            if ((double)sp > (double)num94 + 0.25) {
                proj->velocity.x *= 0.9f;
                proj->velocity.y *= 0.9f;
            }
        }
        proj->velocity.x = (proj->velocity.x * 34.0f + num85) / 35.0f;
        proj->velocity.y = (proj->velocity.y * 34.0f + num91) / 35.0f;
    } else if (t == 875) {
        /* Projectile.cs 43184-43200. */
        if (num93 < (float)num84) {
            if (proj->velocity.x < num85)
                proj->velocity.x += num83;
            else if (proj->velocity.x > num85)
                proj->velocity.x -= num83;
            if (proj->velocity.y < num91)
                proj->velocity.y += num83;
            else if (proj->velocity.y > num91)
                proj->velocity.y -= num83;
        } else {
            /* Vector2.Lerp(velocity, (num85, num91), 0.75f). */
            proj->velocity.x = proj->velocity.x + (num85 - proj->velocity.x) * 0.75f;
            proj->velocity.y = proj->velocity.y + (num91 - proj->velocity.y) * 0.75f;
        }
    } else {
        if (proj->velocity.x < num85) {
            proj->velocity.x += num83;
            if (proj->velocity.x < 0.0f)
                proj->velocity.x += num83 * 1.5f;
        }
        if (proj->velocity.x > num85) {
            proj->velocity.x -= num83;
            if (proj->velocity.x > 0.0f)
                proj->velocity.x -= num83 * 1.5f;
        }
        if (proj->velocity.y < num91) {
            proj->velocity.y += num83;
            if (proj->velocity.y < 0.0f)
                proj->velocity.y += num83 * 1.5f;
        }
        if (proj->velocity.y > num91) {
            proj->velocity.y -= num83;
            if (proj->velocity.y > 0.0f)
                proj->velocity.y -= num83 * 1.5f;
        }
    }
    if (t == 111)
        proj->frame = 7;
    if (IS_PYGMY(t) && proj->frame < 12) {
        /* Projectile.cs 43229-43232. */
        proj->frame = tr_rng_next_range(&sim->main_rand, 12, 18, 43230u);
        proj->frame_counter = 0;
    }
    if (t != 313) {
        if ((double)proj->velocity.x > 0.5)
            proj->sprite_direction = -1;
        else if ((double)proj->velocity.x < -0.5)
            proj->sprite_direction = 1;
    }
    rc = fly_frames(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return fly_dust(sim, proj);
}

static int pet_solid(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj);

/* Walking minion state shared with the frame chain (Projectile.cs 44116-44118).
 * Per-call scratch, not sim state: reset at the top of every walking-minion
 * update before any read (docs/mutable-statics.tsv review). */
static int s_flag13;
static tr_tick_vec2_t s_vector12;
static int s_flag14;
/* flag2 / flag3 at the frame chain (268 hops on them, Projectile.cs 45605). */
static int s_walk_flag2;
static int s_walk_flag3;

static int pygmy_attack(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl,
                        int *flag2, int *flag3)
{
    /* Pygmies. Projectile.cs 43994-44113. */
    float num115 = (float)(40 * proj->minion_pos);
    int32_t num116 = 30, num117 = 60;
    float num118, num119, num120, num121, num123 = 20.0f, num131;
    int32_t num122 = -1, num127;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    const tr_tick_npc_t *tn;

    proj->local_ai[0] -= 1.0f;
    if (proj->local_ai[0] < 0.0f)
        proj->local_ai[0] = 0.0f;
    if (proj->ai[1] > 0.0f) {
        proj->ai[1] -= 1.0f;
        return TR_TICK_OK;
    }
    num118 = proj->position.x;
    num119 = proj->position.y;
    num120 = 100000.0f;
    num121 = num120;
    tn = owner_minion_target(sim, pl);
    if (tn && npc_chaseable(tn)) {
        float num124 = tn->position.x + (float)(tn->width / 2);
        float num125 = tn->position.y + (float)(tn->height / 2);
        float num126 = fabsf(cx - num124) + fabsf(cy - num125);

        if (num126 < num120) {
            if (num122 == -1 && num126 <= num121) {
                num121 = num126;
                num118 = num124;
                num119 = num125;
            }
            if (proj_can_hit_npc(sim, proj, tn)) {
                num120 = num126;
                num118 = num124;
                num119 = num125;
                num122 = tn->who_am_i;
            }
        }
    }
    if (num122 == -1) {
        for (num127 = 0; num127 < 200 && num127 < sim->npc_count; num127++) {
            const tr_tick_npc_t *n = &sim->npcs[num127];
            float num128, num129, num130;

            if (!npc_chaseable(n))
                continue;
            num128 = n->position.x + (float)(n->width / 2);
            num129 = n->position.y + (float)(n->height / 2);
            num130 = fabsf(cx - num128) + fabsf(cy - num129);
            if (num130 < num120) {
                if (num122 == -1 && num130 <= num121) {
                    num121 = num130;
                    num118 = num128 + n->velocity.x * num123;
                    num119 = num129 + n->velocity.y * num123;
                }
                if (proj_can_hit_npc(sim, proj, n)) {
                    num120 = num130;
                    num118 = num128 + n->velocity.x * num123;
                    num119 = num129 + n->velocity.y * num123;
                    num122 = num127;
                }
            }
        }
    }
    if (num122 == -1 && num121 < num120)
        num120 = num121;
    num131 = 400.0f;
    if ((double)proj->position.y > sim->world.world_surface * 16.0)
        num131 = 200.0f;
    if (num120 < num131 + num115 && num122 == -1) {
        float num132 = num118 - cx;

        if (num132 < -5.0f) {
            *flag2 = 1;
            *flag3 = 0;
        } else if (num132 > 5.0f) {
            *flag3 = 1;
            *flag2 = 0;
        }
    } else if (num122 >= 0 && num120 < 800.0f + num115) {
        float num133 = num118 - cx;

        proj->local_ai[0] = (float)num117;
        if (num133 > 450.0f || num133 < -450.0f) {
            if (num133 < -50.0f) {
                *flag2 = 1;
                *flag3 = 0;
            } else if (num133 > 50.0f) {
                *flag3 = 1;
                *flag2 = 0;
            }
        } else if (proj->owner == sim->world.my_player) {
            /* Projectile.cs 44085-44108: throw a Pygmy Spear (195). */
            float v11x = proj->position.x + (float)proj->width * 0.5f;
            float v11y = proj->position.y + (float)(proj->height / 2) - 8.0f;
            float num134, num135, num136, num137;
            tr_tick_projectile_t *child;
            int32_t slot = -1;
            int rc;

            proj->ai[1] = (float)num116;
            num134 = num118 - v11x + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 44087u);
            num135 = fabsf(num134) * 0.1f;
            num135 = num135 * (float)tr_rng_next_range(&sim->main_rand, 0, 100, 44089u) * 0.001f;
            num136 = num119 - v11y + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 44090u)
                - num135;
            num137 = (float)sqrt((double)(num134 * num134 + num136 * num136));
            num137 = 11.0f / num137;
            num134 *= num137;
            num136 *= num137;
            rc = tr_projectile_new(sim, v11x, v11y, num134, num136, 195, proj->damage,
                                   proj->knock_back, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                   &slot);
            if (rc != TR_TICK_OK)
                return rc;
            child = &sim->projectiles[slot];
            child->who_am_i = slot;
            /* ApplyStatsFromSource, parent projectile (Projectile.TML.cs 119-160);
             * same shape as AI_062's minion shots. */
            child->original_damage = child->damage;
            child->crit += proj->crit;
            child->armor_penetration += proj->armor_penetration;
            child->banner_id_to_respond_to = proj->banner_id_to_respond_to;
            if (pl->channel_shot_cache.projectile_type_expected == child->type)
                pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
            child->time_left = 300;
            if (num134 < 0.0f)
                proj->direction = -1;
            if (num134 > 0.0f)
                proj->direction = 1;
            proj->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int slime_spider_attack(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                               tr_tick_player_t *pl, int *flag2, int *flag3)
{
    /* Baby Slime 266 and spiders 390-392. Projectile.cs 44119-44323. */
    int32_t t = proj->type;
    float num141 = (float)(40 * proj->minion_pos);
    int32_t num142 = 60, num147 = -1, num149;
    float num143, num144, num145, num146, num158;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    const tr_tick_npc_t *tn;
    int flag15 = 0;

    proj->local_ai[0] -= 1.0f;
    if (proj->local_ai[0] < 0.0f)
        proj->local_ai[0] = 0.0f;
    if (proj->ai[1] > 0.0f) {
        proj->ai[1] -= 1.0f;
        return TR_TICK_OK;
    }
    num143 = proj->position.x;
    num144 = proj->position.y;
    num145 = 100000.0f;
    num146 = num145;
    tn = owner_minion_target(sim, pl);
    if (tn && npc_chaseable(tn)) {
        float x = tn->position.x + (float)(tn->width / 2);
        float y = tn->position.y + (float)(tn->height / 2);
        float num148 = fabsf(cx - x) + fabsf(cy - y);

        if (num148 < num145) {
            if (num147 == -1 && num148 <= num146) {
                num146 = num148;
                num143 = x;
                num144 = y;
            }
            if (proj_can_hit_npc(sim, proj, tn)) {
                num145 = num148;
                num143 = x;
                num144 = y;
                num147 = tn->who_am_i;
            }
        }
    }
    if (num147 == -1) {
        for (num149 = 0; num149 < 200 && num149 < sim->npc_count; num149++) {
            const tr_tick_npc_t *n = &sim->npcs[num149];
            float num150, num151, num152;

            if (!npc_chaseable(n))
                continue;
            num150 = n->position.x + (float)(n->width / 2);
            num151 = n->position.y + (float)(n->height / 2);
            num152 = fabsf(cx - num150) + fabsf(cy - num151);
            if (num152 < num145) {
                if (num147 == -1 && num152 <= num146) {
                    num146 = num152;
                    num143 = num150;
                    num144 = num151;
                }
                if (proj_can_hit_npc(sim, proj, n)) {
                    num145 = num152;
                    num143 = num150;
                    num144 = num151;
                    num147 = num149;
                }
            }
        }
    }
    if (IS_SPIDER(t) && !pet_solid(sim, proj))
        proj->tile_collide = 1;
    if (num147 == -1 && num146 < num145) {
        num145 = num146;
    } else if (num147 >= 0) {
        s_flag13 = 1;
        s_vector12.x = num143 - cx;
        s_vector12.y = num144 - cy;
        if (IS_SPIDER(t)) {
            const tr_tick_npc_t *n = &sim->npcs[num147];
            int32_t rx = (int32_t)proj->position.x, ry = (int32_t)proj->position.y;
            int32_t vxr, vyr, vw, vh, num155 = 10;

            if (n->position.y > proj->position.y + (float)proj->height) {
                const tr_world_t *w = &sim->ck->world;
                int32_t num153 = (int32_t)(cx / 16.0f);
                int32_t num154 = (int32_t)((proj->position.y + (float)proj->height + 1.0f) / 16.0f);

                if (!tile_in(w, num153, num154))
                    return fail_line(sim, 44183);
                if (tile_active(w, num153, num154)
                    && tr_tile_sets_platforms(tile_type_at(w, num153, num154)))
                    proj->tile_collide = 0;
            }
            vxr = (int32_t)n->position.x - num155;
            vyr = (int32_t)n->position.y - num155;
            vw = n->width + num155 * 2;
            vh = n->height + num155 * 2;
            if (rect_intersects(rx, ry, proj->width, proj->height, vxr, vyr, vw, vh)) {
                float v13x = (n->position.x + (float)(n->width / 2)) - cx;
                float v13y = (n->position.y + (float)(n->height / 2)) - cy;
                int32_t num156;

                s_flag14 = 1;
                if (proj->velocity.y > 0.0f && v13y < 0.0f)
                    proj->velocity.y *= 0.5f;
                if (proj->velocity.y < 0.0f && v13y > 0.0f)
                    proj->velocity.y *= 0.5f;
                if (proj->velocity.x > 0.0f && v13x < 0.0f)
                    proj->velocity.x *= 0.5f;
                if (proj->velocity.x < 0.0f && v13x > 0.0f)
                    proj->velocity.x *= 0.5f;
                if (vlen(v13x, v13y) > 14.0f) {
                    vnorm(&v13x, &v13y);
                    v13x *= 14.0f;
                    v13y *= 14.0f;
                }
                proj->rotation = (proj->rotation * 5.0f + to_rotation(v13x, v13y)
                                  + (float)3.14159265358979323846 / 2.0f) / 6.0f;
                /* FNA Vector2 / float multiplies by the reciprocal. */
                proj->velocity.x = (proj->velocity.x * 9.0f + v13x) * (1.0f / 10.0f);
                proj->velocity.y = (proj->velocity.y * 9.0f + v13y) * (1.0f / 10.0f);
                for (num156 = 0; num156 < TR_TICK_SIM_PROJECTILE_CAP; num156++) {
                    tr_tick_projectile_t *o = &sim->projectiles[num156];
                    float ocx = o->position.x + (float)(o->width / 2);
                    float ocy = o->position.y + (float)(o->height / 2);
                    float mcx = proj->position.x + (float)(proj->width / 2);
                    float mcy = proj->position.y + (float)(proj->height / 2);

                    if (proj->who_am_i != num156 && proj->owner == o->owner && IS_SPIDER(o->type)
                        && vlen(ocx - mcx, ocy - mcy) < 15.0f) {
                        float num157 = 0.5f;

                        if (mcy > ocy) {
                            o->velocity.y -= num157;
                            proj->velocity.y += num157;
                        } else {
                            o->velocity.y += num157;
                            proj->velocity.y -= num157;
                        }
                        if (mcx > ocx) {
                            proj->velocity.x += num157;
                            o->velocity.x -= num157;
                        } else {
                            proj->velocity.x -= num157;
                            /* Projectile.cs 44247: the vanilla code pushes Y here. */
                            o->velocity.y += num157;
                        }
                    }
                }
            }
        }
    }
    num158 = 300.0f;
    if ((double)proj->position.y > sim->world.world_surface * 16.0)
        num158 = 150.0f;
    if (IS_SPIDER(t)) {
        num158 = 500.0f;
        if ((double)proj->position.y > sim->world.world_surface * 16.0)
            num158 = 250.0f;
    }
    if (num145 < num158 + num141 && num147 == -1) {
        float num159 = num143 - cx;

        if (num159 < -5.0f) {
            *flag2 = 1;
            *flag3 = 0;
        } else if (num159 > 5.0f) {
            *flag3 = 1;
            *flag2 = 0;
        }
    }
    if (IS_SPIDER(t) && proj->local_ai[1] > 0.0f) {
        flag15 = 1;
        proj->local_ai[1] -= 1.0f;
    }
    if (num147 >= 0 && num145 < 800.0f + num141) {
        float num160 = num143 - cx;
        float ccy = proj->position.y + (float)(proj->height / 2);

        proj->friendly = 1;
        proj->local_ai[0] = (float)num142;
        if (num160 < -10.0f) {
            *flag2 = 1;
            *flag3 = 0;
        } else if (num160 > 10.0f) {
            *flag3 = 1;
            *flag2 = 0;
        }
        if (num144 < ccy - 100.0f && num160 > -50.0f && num160 < 50.0f
            && proj->velocity.y == 0.0f) {
            float num161 = fabsf(num144 - ccy);

            if (num161 < 120.0f)
                proj->velocity.y = -10.0f;
            else if (num161 < 210.0f)
                proj->velocity.y = -13.0f;
            else if (num161 < 270.0f)
                proj->velocity.y = -15.0f;
            else if (num161 < 310.0f)
                proj->velocity.y = -17.0f;
            else if (num161 < 380.0f)
                proj->velocity.y = -18.0f;
        }
        if (flag15) {
            proj->friendly = 0;
            if (proj->velocity.x < 0.0f)
                *flag2 = 1;
            else if (proj->velocity.x > 0.0f)
                *flag3 = 1;
        }
    } else {
        proj->friendly = 0;
    }
    return TR_TICK_OK;
}

static int spider_line_to_owner(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                                const tr_tick_player_t *pl)
{
    /* Collision.CanHitLine(base.Center, 1, 1, player.Center, 1, 1). */
    tr_collision_query_t cq;

    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, proj->position.x + (float)(proj->width / 2),
                                     proj->position.y + (float)(proj->height / 2), 1, 1,
                                     pl->position.x + (float)(pl->width / 2),
                                     pl->position.y + (float)(pl->height / 2), 1, 1);
}

static void resize_bottom(tr_tick_projectile_t *proj, int32_t size)
{
    proj->position.y += (float)proj->height;
    proj->height = size;
    proj->position.y -= (float)proj->height;
    proj->position.x += (float)(proj->width / 2);
    proj->width = size;
    proj->position.x -= (float)(proj->width / 2);
}

static int spider_walk_frames(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              tr_tick_player_t *pl, int flag16)
{
    /* Spider minions. Projectile.cs 45772-45917. */
    const tr_world_t *w = &sim->ck->world;
    int32_t i4 = (int32_t)((proj->position.x + (float)(proj->width / 2)) / 16.0f);
    int32_t num203 = (int32_t)((proj->position.y + (float)(proj->height / 2)) / 16.0f);
    int32_t num204 = 0, k;

    /* Framing.GetTileSafely: out-of-world tiles read as empty. */
    for (k = -1; k <= 1; k++) {
        if (tile_in(w, i4, num203 + k) && w->wall_type[tr_tile_id(w, i4, num203 + k)] > 0)
            num204++;
    }
    if (num204 > 1) {
        float num205 = 9.0f;
        float num206 = (float)(40 * (proj->minion_pos + 1));
        float v11x, v11y, len;

        resize_bottom(proj, 34);
        v11x = (pl->position.x + (float)(pl->width / 2))
            - (proj->position.x + (float)(proj->width / 2));
        v11y = (pl->position.y + (float)(pl->height / 2))
            - (proj->position.y + (float)(proj->height / 2));
        if (s_flag13) {
            v11x = s_vector12.x;
            v11y = s_vector12.y;
            num206 = 10.0f;
        } else if (!spider_line_to_owner(sim, proj, pl)) {
            proj->ai[0] = 1.0f;
        }
        len = vlen(v11x, v11y);
        if (len < num206) {
            proj->velocity.x *= 0.9f;
            proj->velocity.y *= 0.9f;
            if ((double)(fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) < 0.1) {
                proj->velocity.x *= 0.0f;
                proj->velocity.y *= 0.0f;
            }
        } else if (len < 800.0f || !s_flag13) {
            /* SafeNormalize(Vector2.Zero): Normalize, NaN to zero. */
            float nx = v11x, ny = v11y;

            vnorm(&nx, &ny);
            if (isnan(nx) || isnan(ny)) {
                nx = 0.0f;
                ny = 0.0f;
            }
            /* FNA Vector2 / float multiplies by the reciprocal. */
            proj->velocity.x = (proj->velocity.x * 9.0f + nx * num205) * (1.0f / 10.0f);
            proj->velocity.y = (proj->velocity.y * 9.0f + ny * num205) * (1.0f / 10.0f);
        }
        if (vlen(v11x, v11y) >= num206) {
            proj->sprite_direction = proj->direction;
            proj->rotation = to_rotation(proj->velocity.x, proj->velocity.y)
                + (float)3.14159265358979323846 / 2.0f;
        } else {
            proj->rotation = to_rotation(v11x, v11y) + (float)3.14159265358979323846 / 2.0f;
        }
        proj->frame_counter += (int32_t)(fabsf(proj->velocity.x) + fabsf(proj->velocity.y));
        if (proj->frame_counter > 5) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame > 7)
            proj->frame = 4;
        if (proj->frame < 4)
            proj->frame = 7;
        return TR_TICK_OK;
    }
    if (!s_flag14)
        proj->rotation = 0.0f;
    if (proj->direction == -1)
        proj->sprite_direction = 1;
    if (proj->direction == 1)
        proj->sprite_direction = -1;
    resize_bottom(proj, 30);
    if (!s_flag13 && !spider_line_to_owner(sim, proj, pl))
        proj->ai[0] = 1.0f;
    if (!s_flag14 && proj->frame >= 4 && proj->frame <= 7) {
        float v15x = (pl->position.x + (float)(pl->width / 2))
            - (proj->position.x + (float)(proj->width / 2));
        float v15y = (pl->position.y + (float)(pl->height / 2))
            - (proj->position.y + (float)(proj->height / 2));
        float num207;

        if (s_flag13) {
            v15x = s_vector12.x;
            v15y = s_vector12.y;
        }
        (void)v15x;
        num207 = 0.0f - v15y;
        if (!(v15y > 0.0f)) {
            if (num207 < 120.0f)
                proj->velocity.y = -10.0f;
            else if (num207 < 210.0f)
                proj->velocity.y = -13.0f;
            else if (num207 < 270.0f)
                proj->velocity.y = -15.0f;
            else if (num207 < 310.0f)
                proj->velocity.y = -17.0f;
            else if (num207 < 380.0f)
                proj->velocity.y = -18.0f;
        }
    }
    if (s_flag14) {
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame >= 8)
            proj->frame = 4;
        if (proj->frame <= 3)
            proj->frame = 7;
    } else if (proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8) {
        if (flag16) {
            proj->frame = 0;
            proj->frame_counter = 0;
        } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
            proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
            proj->frame_counter++;
            if (proj->frame_counter > 5) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 2)
                proj->frame = 0;
        } else {
            proj->frame = 0;
            proj->frame_counter = 0;
        }
    } else {
        proj->frame_counter = 0;
        proj->frame = 3;
    }
    proj->velocity.y += 0.4f;
    if (proj->velocity.y > 10.0f)
        proj->velocity.y = 10.0f;
    return TR_TICK_OK;
}

static int walk_frames_simple(tr_tick_projectile_t *proj, int flag16, int ground_strict,
                              double xmin, int32_t step_lim, int32_t loop_hi, int32_t loop_lo,
                              int32_t air_frame)
{
    /* The common walking animation shape (frameCounter += |vx| + 1). */
    int on_ground = ground_strict ? proj->velocity.y == 0.0f
                                  : (proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8);
    if (on_ground) {
        if (flag16) {
            proj->frame = 0;
            proj->frame_counter = 0;
        } else if ((double)proj->velocity.x < -xmin || (double)proj->velocity.x > xmin) {
            proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
            proj->frame_counter++;
            if (proj->frame_counter > step_lim) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > loop_hi)
                proj->frame = loop_lo;
        } else {
            proj->frame = 0;
            proj->frame_counter = 0;
        }
    } else {
        proj->frame_counter = 0;
        proj->frame = air_frame;
    }
    return TR_TICK_OK;
}

static void gravity_pet(tr_tick_projectile_t *proj, float cap)
{
    proj->velocity.y += 0.4f;
    if (proj->velocity.y > cap)
        proj->velocity.y = cap;
}

static int walk_frames(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl,
                       int flag16, int flag7)
{
    /* Projectile.cs AI_026 walking frame chains, Projectile.cs 44541-46514. */
    int32_t t = proj->type;
    float pcx = pl->position.x + (float)(pl->width / 2);
    float cx = proj->position.x + (float)(proj->width / 2);

    if (IS_PYGMY(t)) {
        /* Projectile.cs 45512-45565. */
        if (proj->ai[1] > 0.0f) {
            if (proj->local_ai[1] == 0.0f) {
                proj->local_ai[1] = 1.0f;
                proj->frame = 1;
            }
            if (proj->frame != 0) {
                proj->frame_counter++;
                if (proj->frame_counter > 4) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 4)
                    proj->frame = 0;
            }
        } else if (proj->velocity.y == 0.0f) {
            proj->local_ai[1] = 0.0f;
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame < 5)
                    proj->frame = 5;
                if (proj->frame >= 11)
                    proj->frame = 5;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (proj->velocity.y < 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 4;
        } else if (proj->velocity.y > 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 4;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 266) {
        /* Projectile.cs 46082-46112. */
        if (proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8) {
            if (flag16)
                proj->frame_counter++;
            else
                proj->frame_counter += 3;
        } else {
            proj->frame_counter += 5;
        }
        if (proj->frame_counter >= 20) {
            proj->frame_counter -= 20;
            proj->frame++;
        }
        if (proj->frame > 1)
            proj->frame = 0;
        if (proj->wet && pl->position.y + (float)pl->height < proj->position.y + (float)proj->height
            && proj->local_ai[0] == 0.0f) {
            if (proj->velocity.y > -4.0f)
                proj->velocity.y -= 0.2f;
            if (proj->velocity.y > 0.0f)
                proj->velocity.y *= 0.95f;
        } else {
            proj->velocity.y += 0.4f;
        }
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        return TR_TICK_OK;
    }
    if (IS_SPIDER(t))
        return spider_walk_frames(sim, proj, pl, flag16);
    if (t == 956) {
        /* Projectile.cs 44553-44591. */
        if (proj->alpha > 0) {
            int rc = bernie_dust(sim, proj);

            if (rc != TR_TICK_OK)
                return rc;
            proj->alpha -= 5;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        if (proj->velocity.y != 0.0f) {
            proj->frame = 10;
        } else if (flag16) {
            proj->sprite_direction = 1;
            if (pcx < cx)
                proj->sprite_direction = -1;
            proj->frame = 0;
        } else {
            proj->frame_counter += (int32_t)vlen(proj->velocity.x, proj->velocity.y);
            if (proj->frame_counter > 7) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 1 || proj->frame > 9)
                proj->frame = 1;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 959) {
        /* Projectile.cs 44631-44657. */
        if (proj->velocity.y != 0.0f) {
            proj->frame = proj->velocity.y > 0.0f ? 10 : 9;
        } else if (flag16) {
            proj->sprite_direction = 1;
            if (pcx < cx)
                proj->sprite_direction = -1;
            proj->frame = 0;
        } else {
            proj->frame_counter += (int32_t)vlen(proj->velocity.x, proj->velocity.y);
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 1 || proj->frame > 8)
                proj->frame = 1;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 881 || t == 934) {
        /* Projectile.cs 45241-45290. */
        proj->sprite_direction = 1;
        if (pcx < cx)
            proj->sprite_direction = -1;
        if (proj->velocity.y > 0.0f) {
            proj->frame_counter++;
            if (proj->frame_counter > 2) {
                proj->frame++;
                if (proj->frame >= 2)
                    proj->frame = 2;
                proj->frame_counter = 0;
            }
        } else if (proj->velocity.y < 0.0f) {
            proj->frame_counter++;
            if (proj->frame_counter > 2) {
                proj->frame++;
                if (proj->frame >= 5)
                    proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (proj->frame == 0) {
            proj->frame = 0;
        } else if (++proj->frame_counter > 3) {
            proj->frame++;
            if (proj->frame >= 6)
                proj->frame = 0;
            proj->frame_counter = 0;
        }
        if (proj->wet && pl->position.y + (float)pl->height < proj->position.y + (float)proj->height
            && proj->local_ai[0] == 0.0f) {
            if (proj->velocity.y > -4.0f)
                proj->velocity.y -= 0.2f;
            if (proj->velocity.y > 0.0f)
                proj->velocity.y *= 0.95f;
        } else {
            proj->velocity.y += 0.4f;
        }
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
        return TR_TICK_OK;
    }
    if (t == 875) {
        /* Projectile.cs 45291-45322. */
        if (proj->velocity.y != 0.0f) {
            proj->frame = proj->velocity.y < 0.0f ? 3 : 6;
            proj->frame_counter = 0;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            proj->frame = 0;
            proj->frame_counter = 0;
        } else {
            proj->frame_counter += 1 + (int32_t)fabsf(proj->velocity.x * 0.75f);
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 6)
                proj->frame = 0;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 860) {
        /* Projectile.cs 44905-44960. */
        if (proj->velocity.y != 0.0f) {
            proj->local_ai[0] = 0.0f;
            if (proj->frame >= 5) {
                proj->frame = 5;
                proj->frame_counter = 0;
            } else if (++proj->frame_counter > 5) {
                proj->frame++;
                proj->frame_counter = 0;
            }
        } else if (fabsf(proj->velocity.x) < 1.0f) {
            if (proj->local_ai[0] > 800.0f) {
                proj->frame_counter++;
                if (proj->frame_counter > 3) {
                    proj->frame_counter = 0;
                    proj->frame++;
                    if (proj->frame > 3)
                        proj->frame = 3;
                }
                proj->local_ai[0] += 1.0f;
                if (proj->local_ai[0] > 850.0f)
                    proj->local_ai[0] = 0.0f;
                if (proj->frame == 3 && proj->local_ai[0] == 820.0f) {
                    int32_t k;

                    for (k = 0; k < 3 + tr_rng_next_max(&sim->main_rand, 3, 44931u); k++) {
                        int32_t gslot = 600;
                        float gvx, gvy;
                        int rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y + (float)(proj->height / 2) - 10.0f, 0.0f, 0.0f,
                                                 1218, 1.0f, &gslot);

                        if (rc != TR_TICK_OK)
                            return rc;
                        gvx = (float)tr_rng_next_range(&sim->main_rand, 1, 10, 44933u) * 0.3f
                            * (float)(-proj->sprite_direction);
                        gvy = 0.0f - (2.0f + (float)tr_rng_next_max(&sim->main_rand, 4, 44933u) * 0.3f);
                        if (gslot >= 0 && gslot <= 600) {
                            rc = tr_npc_gore_set_vec2(sim, gslot, "velocity", gvx, gvy);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    }
                }
            } else if (proj->frame == 0) {
                proj->local_ai[0] += 1.0f;
                proj->frame = 0;
                proj->frame_counter = 0;
            } else {
                proj->local_ai[0] = 0.0f;
                if (proj->frame > 5) {
                    proj->frame = 5;
                    proj->frame_counter = 0;
                }
                if (++proj->frame_counter > 4) {
                    proj->frame--;
                    proj->frame_counter = 0;
                }
            }
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 859) {
        /* Projectile.cs 44962-45013. */
        if (proj->velocity.y != 0.0f) {
            proj->frame = 4;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            if (proj->frame == 6) {
                if (++proj->frame_counter > 5) {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                }
            } else if (proj->frame > 3) {
                proj->frame = 6;
                proj->frame_counter = 0;
            } else {
                if (++proj->frame_counter > 5) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame < 0 || proj->frame > 3)
                    proj->frame = 0;
            }
        } else {
            float num182 = vlen(proj->velocity.x, proj->velocity.y);
            int32_t num183 = 8;

            if (num182 < 3.0f)
                num183 = 4;
            if (num182 < 1.0f)
                num183 = 2;
            proj->frame_counter += (int32_t)num182;
            if (proj->frame_counter > num183) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 5 || proj->frame > 17)
                proj->frame = 5;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (IN(t, 899, 897, 891)) {
        /* Projectile.cs 45075-45173. */
        proj->sprite_direction = proj->direction;
        if (proj->velocity.y != 0.0f) {
            proj->frame = 1;
            proj->frame_counter = 0;
        } else if (flag16) {
            if (t == 891) {
                proj->sprite_direction = pl->direction;
            } else {
                proj->sprite_direction = 1;
                if (pcx < cx)
                    proj->sprite_direction = -1;
            }
            proj->frame = 0;
            proj->frame_counter = 0;
        } else {
            proj->frame_counter += 1 + (int32_t)fabsf(proj->velocity.x * 0.3f);
            if (proj->frame < 2) {
                proj->frame = 2;
                proj->frame_counter = 0;
            }
            if (proj->frame_counter > 4) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > (t == 899 ? 9 : (t == 897 ? 7 : 8)))
                proj->frame = 2;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (IN(t, 958, 994, 998, 1004)) {
        /* Projectile.cs 44592-44630 (958), 44658-44684 (998),
         * 44712-44738 (1004), 44739-44772 (994). */
        if (proj->velocity.y != 0.0f) {
            if (t == 958)
                proj->local_ai[0] = 0.0f;
            proj->frame = (t == 958 || t == 994) ? 4 : 1;
        } else if (flag16) {
            if (t == 958 || t == 994) {
                proj->sprite_direction = 1;
                if (pcx < cx)
                    proj->sprite_direction = -1;
            } else {
                proj->sprite_direction = -1;
                if (pcx < cx)
                    proj->sprite_direction = 1;
            }
            if (t == 958) {
                proj->local_ai[0] += 1.0f;
                if (proj->local_ai[0] > 200.0f) {
                    proj->frame = 1 + (int32_t)(proj->local_ai[0] - 200.0f) / 6;
                    if (proj->local_ai[0] >= 218.0f) {
                        proj->frame = 0;
                        proj->local_ai[0] = (float)tr_rng_next_max(&sim->main_rand, 100, 44607u);
                    }
                } else {
                    proj->frame = 0;
                }
            } else if (t == 994) {
                proj->frame_counter++;
                if (proj->frame_counter > 5) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 3)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
            }
        } else {
            float sp = vlen(proj->velocity.x, proj->velocity.y);
            int32_t lo = (t == 958 || t == 994) ? 5 : (t == 998 ? 0 : 2);
            int32_t hi = (t == 958 || t == 994) ? 12 : (t == 998 ? 5 : 9);

            if (t == 958)
                proj->local_ai[0] = 0.0f;
            proj->frame_counter += (int32_t)sp;
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < lo || proj->frame > hi)
                proj->frame = lo;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (IN(t, 900, 890, 884)) {
        /* Projectile.cs 45041-45074 (900), 45174-45207 (890), 45208-45240 (884). */
        proj->sprite_direction = proj->direction;
        if (proj->velocity.y != 0.0f) {
            if (t == 884 && proj->velocity.y < 0.0f)
                proj->frame = 9;
            else
                proj->frame = 1;
            proj->frame_counter = 0;
        } else if (flag16) {
            proj->sprite_direction = 1;
            if (pcx < cx)
                proj->sprite_direction = -1;
            proj->frame = 0;
            proj->frame_counter = 0;
        } else if (t == 884) {
            proj->frame_counter += 1 + (int32_t)fabsf(proj->velocity.x * 0.5f);
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 8)
                proj->frame = 2;
        } else {
            proj->frame_counter += 1 + (int32_t)fabsf(proj->velocity.x * 0.3f);
            if (proj->frame < 2) {
                proj->frame = 2;
                proj->frame_counter = 0;
            }
            if (proj->frame_counter > 4) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > (t == 900 ? 9 : 7))
                proj->frame = 2;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 825) {
        /* Projectile.cs 45361-45446. */
        if (proj->velocity.y != 0.0f) {
            proj->local_ai[0] = 0.0f;
            proj->frame = 12;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            if (proj->frame >= 1 && proj->frame <= 2) {
                proj->local_ai[0] = 0.0f;
                if (++proj->frame_counter > 5) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 2)
                    proj->frame = 0;
            } else if (proj->frame >= 3 && proj->frame <= 11) {
                proj->local_ai[0] = 0.0f;
                if (++proj->frame_counter > 5) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 11)
                    proj->frame = 0;
            } else {
                if (proj->frame == 13) {
                    if (++proj->frame_counter > 8) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                    if (proj->frame == 14)
                        proj->frame = 0;
                }
                if (proj->frame != 0)
                    proj->frame = 13;
                else
                    proj->frame = 0;
                if (proj->frame == 0) {
                    proj->local_ai[0] += 1.0f;
                    if (proj->local_ai[0] > 300.0f
                        && tr_rng_next_max(&sim->main_rand, 50, 45409u) == 0) {
                        switch (tr_rng_next_max(&sim->main_rand, 2, 45410u)) {
                        case 0: proj->frame = 1; break;
                        case 1: proj->frame = 3; break;
                        default: break;
                        }
                    }
                }
            }
        } else {
            int32_t num187 = 3;
            float num188 = vlen(proj->velocity.x, proj->velocity.y);

            proj->local_ai[0] = 0.0f;
            if (num188 > 4.0f)
                num187 = 2;
            else if (num188 > 2.0f)
                num187 = 1;
            if (++proj->frame_counter > num187) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 13)
                proj->frame = 13;
            if (proj->frame > 19)
                proj->frame = 14;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 209) {
        /* Projectile.cs 46377-46417. */
        if (proj->alpha > 0) {
            proj->alpha -= 5;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.1 || (double)proj->velocity.x > 0.1) {
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 11)
                    proj->frame = 2;
                if (proj->frame < 2)
                    proj->frame = 2;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else {
            proj->frame = 1;
            proj->frame_counter = 0;
            proj->rotation = 0.0f;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 269) {
        /* Projectile.cs 45634-45668. */
        if (proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                int32_t ds = 6000;
                int rc = pet_dust(sim, proj->position.x,
                                  proj->position.y + (float)proj->height - 2.0f, proj->width, 6,
                                  76, 0.0f, 0.0f, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc != TR_TICK_OK)
                    return rc;
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 3)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else {
            proj->frame_counter = 0;
            proj->frame = 2;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 268) {
        /* Projectile.cs 45570-45633. */
        if (proj->velocity.y == 0.0f) {
            int32_t n = 3;

            if (proj->frame > 5)
                proj->frame_counter = 0;
            if (flag16) {
                proj->frame_counter++;
                if (proj->frame_counter < n)
                    proj->frame = 0;
                else if (proj->frame_counter < n * 2)
                    proj->frame = 1;
                else if (proj->frame_counter < n * 3)
                    proj->frame = 2;
                else if (proj->frame_counter < n * 4)
                    proj->frame = 3;
                else
                    proj->frame_counter = n * 4;
            } else {
                proj->velocity.x *= 0.8f;
                proj->frame_counter++;
                if (proj->frame_counter < n) {
                    proj->frame = 0;
                } else if (proj->frame_counter < n * 2) {
                    proj->frame = 1;
                } else if (proj->frame_counter < n * 3) {
                    proj->frame = 2;
                } else if (proj->frame_counter < n * 4) {
                    proj->frame = 3;
                } else if (s_walk_flag2 || s_walk_flag3) {
                    int32_t k;

                    proj->velocity.x *= 2.0f;
                    proj->frame = 4;
                    proj->velocity.y = -6.1f;
                    proj->frame_counter = 0;
                    for (k = 0; k < 4; k++) {
                        int32_t ds = 6000;
                        int rc = pet_dust(sim, proj->position.x,
                                          proj->position.y + (float)proj->height - 2.0f,
                                          proj->width, 4, 5, 0.0f, 0.0f, 0, 1.0f, &ds);

                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x,
                                                          proj->velocity.y);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_scale_velocity(sim, ds, 0.4f, 0.4f);
                        if (rc != TR_TICK_OK)
                            return rc;
                    }
                } else {
                    proj->frame_counter = n * 4;
                }
            }
        } else if (proj->velocity.y < 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 5;
        } else {
            proj->frame = 4;
            proj->frame_counter = 3;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 236) {
        /* Projectile.cs 45980-46013. */
        if (proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                if (proj->frame < 2)
                    proj->frame = 2;
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 8)
                    proj->frame = 2;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else {
            proj->frame_counter = 0;
            proj->frame = 1;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 200) {
        /* Projectile.cs 46304-46347. */
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.1 || (double)proj->velocity.x > 0.1) {
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 5)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else {
            proj->rotation = proj->velocity.x * 0.1f;
            proj->frame_counter++;
            if (proj->velocity.y < 0.0f)
                proj->frame_counter += 2;
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 9)
                proj->frame = 6;
            if (proj->frame < 6)
                proj->frame = 6;
        }
        proj->velocity.y += 0.1f;
        if (proj->velocity.y > 4.0f)
            proj->velocity.y = 4.0f;
        return TR_TICK_OK;
    }
    if (t == 208) {
        /* Projectile.cs 46348-46376. */
        if (proj->velocity.y == 0.0f && flag16) {
            if (pcx < cx)
                proj->direction = -1;
            else if (pcx > cx)
                proj->direction = 1;
            proj->rotation = 0.0f;
            proj->frame = 0;
        } else {
            proj->rotation = proj->velocity.x * 0.075f;
            proj->frame_counter++;
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 4)
                proj->frame = 1;
            if (proj->frame < 1)
                proj->frame = 1;
        }
        proj->velocity.y += 0.1f;
        if (proj->velocity.y > 4.0f)
            proj->velocity.y = 4.0f;
        return TR_TICK_OK;
    }
    if (t == 398) {
        /* Projectile.cs 46485-46515. */
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                proj->frame_counter += (int32_t)fabsf(proj->velocity.x);
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 5)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (proj->velocity.y != 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 5;
        }
        gravity_pet(proj, 10.0f);
        return TR_TICK_OK;
    }
    if (t == 1003 || t == 858) {
        if (proj->velocity.y != 0.0f) {
            proj->frame = 1;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            proj->frame = 0;
        } else {
            float sp = vlen(proj->velocity.x, proj->velocity.y);
            proj->frame_counter += tr_f32_to_i32(sp);
            if (proj->frame_counter > (t == 1003 ? 6 : 3)) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 2 || proj->frame > (t == 1003 ? 11 : 9))
                proj->frame = 2;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 960) {
        if (proj->velocity.y != 0.0f) {
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = 0.0f;
            proj->frame_counter = 0;
            proj->frame = 4;
        } else if (flag16) {
            if (!flag7) {
                proj->sprite_direction = 1;
                if (pcx < cx)
                    proj->sprite_direction = -1;
            }
            if (proj->frame >= 5 && proj->frame < 12) {
                proj->frame_counter++;
                if (proj->frame_counter > 3) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 12)
                    proj->frame = 0;
            } else if (chester_tracked(sim, proj)) {
                /* Projectile.cs 44798-44823. */
                if (proj->local_ai[0] == 0.0f) {
                    if (proj->local_ai[1] == 0.0f) {
                        proj->local_ai[1] = 1.0f;
                        proj->frame_counter = 0;
                    }
                    proj->frame = 13;
                    proj->frame_counter++;
                    if (proj->frame_counter > 6) {
                        proj->local_ai[0] = 1.0f;
                        proj->frame = 14;
                        proj->frame_counter = 0;
                    }
                } else {
                    proj->frame_counter++;
                    if (proj->frame_counter > 6) {
                        proj->frame++;
                        if (proj->frame > 18)
                            proj->frame = 14;
                        proj->frame_counter = 0;
                    }
                }
            } else {
                proj->local_ai[0] = 0.0f;
                if (proj->local_ai[1] == 1.0f) {
                    proj->local_ai[1] = 0.0f;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 12 && proj->frame <= 19) {
                    proj->frame = 19;
                    proj->frame_counter++;
                    if (proj->frame_counter > 6) {
                        proj->frame = 0;
                        proj->frame_counter = 0;
                    }
                } else {
                    proj->frame_counter++;
                    if (proj->frame_counter >= 24)
                        proj->frame_counter = 0;
                    proj->frame = proj->frame_counter / 6;
                }
            }
        } else {
            float val;
            proj->local_ai[0] = 0.0f;
            proj->local_ai[1] = 0.0f;
            val = vlen(proj->velocity.x, proj->velocity.y);
            proj->frame_counter += tr_f32_to_i32(val > 2.0f ? val : 2.0f);
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 5 || proj->frame > 12)
                proj->frame = 5;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 816 || t == 854) {
        if (proj->velocity.y != 0.0f) {
            proj->frame = t == 816 ? 4 : 7;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            if (++proj->frame_counter > 5) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 0 || proj->frame > 3)
                proj->frame = 0;
        } else {
            int32_t n = t == 816 ? 5 : 3;
            float sp = vlen(proj->velocity.x, proj->velocity.y);
            if (sp > 4.0f)
                n = t == 816 ? 3 : 1;
            else if (sp > 2.0f)
                n = t == 816 ? 4 : 2;
            if (++proj->frame_counter > n) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 4 || proj->frame > (t == 816 ? 10 : 12))
                proj->frame = 4;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 821) {
        if (proj->velocity.y != 0.0f) {
            proj->local_ai[0] = 0.0f;
            proj->frame = 12;
        } else if (flag16) {
            proj->sprite_direction = -1;
            if (pcx < cx)
                proj->sprite_direction = 1;
            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] > 400.0f) {
                int32_t n = 7;
                if (proj->frame == 9)
                    n = 25;
                if (++proj->frame_counter > n) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame < 5)
                    proj->frame = 5;
                if (proj->frame > 11) {
                    proj->local_ai[0] = 0.0f;
                    proj->frame = 0;
                }
            } else {
                if (++proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame < 0 || proj->frame > 4)
                    proj->frame = 0;
            }
        } else {
            int32_t n = 4;
            float sp = vlen(proj->velocity.x, proj->velocity.y);
            proj->local_ai[0] = 0.0f;
            if (sp > 3.0f)
                n = 3;
            if (sp > 5.0f)
                n = 2;
            if (++proj->frame_counter > n) {
                proj->frame++;
                if (n == 0)
                    proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame < 13 || proj->frame > 18)
                proj->frame = 13;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 313) {
        /* Projectile.cs 45669-45771 spider pet: climbs walls (two of the three
         * walls around its center). */
        const tr_world_t *w = &sim->ck->world;
        int32_t i3 = (int32_t)(cx / 16.0f);
        int32_t num197 = (int32_t)((proj->position.y + (float)(proj->height / 2)) / 16.0f);
        int32_t num198 = 0;
        if (tile_in(w, i3, num197) && w->wall_type[tr_tile_id(w, i3, num197)] > 0)
            num198++;
        if (tile_in(w, i3, num197 - 1) && w->wall_type[tr_tile_id(w, i3, num197 - 1)] > 0)
            num198++;
        if (tile_in(w, i3, num197 + 1) && w->wall_type[tr_tile_id(w, i3, num197 + 1)] > 0)
            num198++;
        if (num198 > 1) {
            float v14x, v14y, n199, n200, n201, n202;
            proj->position.y += (float)proj->height;
            proj->height = 34;
            proj->position.y -= (float)proj->height;
            proj->position.x += (float)(proj->width / 2);
            proj->width = 34;
            proj->position.x -= (float)(proj->width / 2);
            v14x = proj->position.x + (float)proj->width * 0.5f;
            v14y = proj->position.y + (float)proj->height * 0.5f;
            n199 = pcx - v14x;
            n200 = pl->position.y + (float)(pl->height / 2) - v14y;
            n201 = vlen(n199, n200);
            n202 = 4.0f / n201;
            n199 *= n202;
            n200 *= n202;
            if (n201 < 120.0f) {
                proj->velocity.x *= 0.9f;
                proj->velocity.y *= 0.9f;
                if ((double)(fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) < 0.1) {
                    proj->velocity.x *= 0.0f;
                    proj->velocity.y *= 0.0f;
                }
            } else {
                proj->velocity.x = (proj->velocity.x * 9.0f + n199) / 10.0f;
                proj->velocity.y = (proj->velocity.y * 9.0f + n200) / 10.0f;
            }
            if (n201 >= 120.0f) {
                proj->sprite_direction = proj->direction;
                proj->rotation = (float)atan2((double)(proj->velocity.y * (float)(-proj->direction)),
                                              (double)(proj->velocity.x * (float)(-proj->direction)));
            }
            proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x) + fabsf(proj->velocity.y));
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 10)
                proj->frame = 5;
            if (proj->frame < 5)
                proj->frame = 10;
        } else {
            proj->rotation = 0.0f;
            if (proj->direction == -1)
                proj->sprite_direction = 1;
            if (proj->direction == 1)
                proj->sprite_direction = -1;
            proj->position.y += (float)proj->height;
            proj->height = 30;
            proj->position.y -= (float)proj->height;
            proj->position.x += (float)(proj->width / 2);
            proj->width = 30;
            proj->position.x -= (float)(proj->width / 2);
            walk_frames_simple(proj, flag16, 0, 0.8, 6, 3, 0, 4);
            gravity_pet(proj, 10.0f);
        }
    } else if (t == 314) {
        walk_frames_simple(proj, flag16, 0, 0.8, 6, 6, 1, 7);
        gravity_pet(proj, 10.0f);
    } else if (t == 319) {
        walk_frames_simple(proj, flag16, 0, 0.8, 8, 5, 2, 1);
        gravity_pet(proj, 10.0f);
    } else if (t == 499 || t == 765) {
        int on_ground = proj->velocity.y >= 0.0f && (double)proj->velocity.y <= 0.8;
        if (on_ground) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                int32_t lo = t == 499 ? 2 : 1;
                if (proj->frame < lo)
                    proj->frame = lo;
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= (t == 499 ? 8 : 6))
                    proj->frame = lo;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (t == 499) {
            proj->frame_counter = 0;
            proj->frame = 1;
        } else {
            proj->frame = 0;
            proj->frame_counter = 0;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 334) {
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                if (proj->frame > 0) {
                    proj->frame_counter += 2;
                    if (proj->frame_counter > 6) {
                        proj->frame++;
                        proj->frame_counter = 0;
                    }
                    if (proj->frame >= 7)
                        proj->frame = 0;
                } else {
                    proj->frame = 0;
                    proj->frame_counter = 0;
                }
            } else if ((double)proj->velocity.x < -0.8 || (double)proj->velocity.x > 0.8) {
                proj->frame_counter += tr_f64_to_i32(fabs((double)proj->velocity.x * 0.75));
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 7 || proj->frame < 1)
                    proj->frame = 1;
            } else if (proj->frame > 0) {
                proj->frame_counter += 2;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 7)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (proj->velocity.y < 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 2;
        } else if (proj->velocity.y > 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 4;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 353) {
        walk_frames_simple(proj, flag16, 1, 0.8, 6, 9, 2, 1);
        gravity_pet(proj, 10.0f);
    } else if (t == 111) {
        if (proj->velocity.y == 0.0f) {
            walk_frames_simple(proj, flag16, 1, 0.8, 6, 6, 0, 0);
        } else {
            proj->frame_counter = 0;
            proj->frame = proj->velocity.y < 0.0f ? 4 : 6;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 112) {
        walk_frames_simple(proj, flag16, 1, 0.8, 6, 2, 0, 1);
        gravity_pet(proj, 10.0f);
    } else if (t == 127) {
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.1 || (double)proj->velocity.x > 0.1) {
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame > 5)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else {
            proj->frame = 0;
            proj->frame_counter = 0;
        }
        gravity_pet(proj, 10.0f);
    } else if (t == 324 || t == 210) {
        if (proj->velocity.y == 0.0f) {
            if ((double)proj->velocity.x < -0.1 || (double)proj->velocity.x > 0.1) {
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (t == 324) {
                    if (proj->frame > 5)
                        proj->frame = 2;
                    if (proj->frame < 2)
                        proj->frame = 2;
                } else if (proj->frame > 6) {
                    proj->frame = 0;
                }
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (t == 324) {
            proj->frame_counter = 0;
            proj->frame = 1;
        } else {
            proj->rotation = proj->velocity.x * 0.05f;
            proj->frame_counter++;
            if (proj->frame_counter > 6) {
                proj->frame++;
                proj->frame_counter = 0;
            }
            if (proj->frame > 11)
                proj->frame = 7;
            if (proj->frame < 7)
                proj->frame = 7;
        }
        gravity_pet(proj, t == 324 ? 14.0f : 10.0f);
    } else {
        return fail_line(sim, 44322);
    }
    return TR_TICK_OK;
}

static int walk_mode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     tr_tick_player_t *pl, int flag2, int flag3, int flag7)
{
    /* Projectile.cs AI_026 walking, Projectile.cs 43993-46516, without the minion
     * (191-194, 266, 390-392) arms. */
    int32_t t = proj->type;
    int flag4 = 0;
    int flag5 = 0;
    int flag16;
    float num164;
    float num165;
    int rc;
    const tr_world_t *w = &sim->ck->world;

    s_flag13 = 0;
    s_vector12.x = 0.0f;
    s_vector12.y = 0.0f;
    s_flag14 = 0;
    if (IS_PYGMY(t)) {
        rc = pygmy_attack(sim, proj, pl, &flag2, &flag3);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 266 || IS_SPIDER(t)) {
        rc = slime_spider_attack(sim, proj, pl, &flag2, &flag3);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[1] != 0.0f) {
        flag2 = 0;
        flag3 = 0;
    } else if (IS_PYGMY(t) && proj->local_ai[0] == 0.0f) {
        proj->direction = pl->direction;
    } else if (IS_SPIDER(t)) {
        /* Projectile.cs 44329-44334. */
        int32_t num162 = (int32_t)((proj->position.x + (float)(proj->width / 2)) / 16.0f);
        int32_t num163 = (int32_t)((proj->position.y + (float)(proj->height / 2)) / 16.0f);

        if (!tile_in(w, num162, num163))
            return fail_line(sim, 44332);
        if (w->wall_type[tr_tile_id(w, num162, num163)] > 0) {
            flag2 = 0;
            flag3 = 0;
        }
    }
    if (t == 127) {
        if ((double)proj->rotation > -0.1 && (double)proj->rotation < 0.1)
            proj->rotation = 0.0f;
        else if (proj->rotation < 0.0f)
            proj->rotation += 0.1f;
        else
            proj->rotation -= 0.1f;
    } else if (t != 313 && !s_flag14) {
        proj->rotation = 0.0f;
    }
    if (!IS_SPIDER(t))
        proj->tile_collide = 1;
    num164 = 0.08f;
    num165 = 6.5f;
    if (t == 127) {
        num165 = 2.0f;
        num164 = 0.04f;
    }
    if (t == 112) {
        num165 = 6.0f;
        num164 = 0.06f;
    }
    if (t == 334) {
        num165 = 8.0f;
        num164 = 0.08f;
    }
    if (t == 268) {
        num165 = 8.0f;
        num164 = 0.4f;
    }
    if (t == 324) {
        num164 = 0.1f;
        num165 = 3.0f;
    }
    if (t == 858) {
        num164 = 0.3f;
        num165 = 7.0f;
    }
    if (IS_MINION26(t)
        || IN(t, 816, 821, 825, 859, 860, 881, 884, 890, 891, 897, 899, 900, 934, 956, 958, 959,
              960, 994, 998, 1003, 1004)) {
        num165 = 6.0f;
        num164 = 0.2f;
        if (num165 < fabsf(pl->velocity.x) + fabsf(pl->velocity.y)) {
            num165 = fabsf(pl->velocity.x) + fabsf(pl->velocity.y);
            num164 = 0.3f;
        }
        if (IS_PYGMY(t))
            num164 *= 2.0f;
    }
    if (t == 875) {
        /* Projectile.cs 44395-44402. */
        num165 = 7.0f;
        num164 = 0.25f;
        if (num165 < fabsf(pl->velocity.x) + fabsf(pl->velocity.y)) {
            num165 = fabsf(pl->velocity.x) + fabsf(pl->velocity.y);
            num164 = 0.35f;
        }
    }
    if (IS_SPIDER(t))
        num164 *= 2.0f;
    if (flag7)
        num165 = 6.0f;
    if (flag2) {
        if ((double)proj->velocity.x > -3.5)
            proj->velocity.x -= num164;
        else
            proj->velocity.x -= num164 * 0.25f;
    } else if (flag3) {
        if ((double)proj->velocity.x < 3.5)
            proj->velocity.x += num164;
        else
            proj->velocity.x += num164 * 0.25f;
    } else {
        proj->velocity.x *= 0.9f;
        if (proj->velocity.x >= 0.0f - num164 && proj->velocity.x <= num164)
            proj->velocity.x = 0.0f;
    }
    if (t == 208) {
        /* Projectile.cs 44428-44435. */
        proj->velocity.x *= 0.95f;
        if ((double)proj->velocity.x > -0.1 && (double)proj->velocity.x < 0.1)
            proj->velocity.x = 0.0f;
        flag2 = 0;
        flag3 = 0;
    }
    if (flag2 || flag3) {
        int32_t num166 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
        int32_t j2 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
        if (t == 236)
            num166 += proj->direction;
        if (flag2)
            num166--;
        if (flag3)
            num166++;
        num166 += tr_f32_to_i32(proj->velocity.x);
        if (wg_solid_tile(sim, num166, j2))
            flag5 = 1;
    }
    if (pl->position.y + (float)pl->height - 8.0f > proj->position.y + (float)proj->height)
        flag4 = 1;
    if (t == 268 && proj->frame_counter < 10)
        flag5 = 0;
    if (t == 860 && proj->velocity.x != 0.0f)
        flag5 = 1; /* Projectile.cs 44460 */
    if ((t == 881 || t == 934) && proj->velocity.x != 0.0f)
        flag5 = 1; /* Projectile.cs 44463 */
    rc = collision_step_up(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->velocity.y == 0.0f || t == 200) {
        if (!flag4 && (proj->velocity.x < 0.0f || proj->velocity.x > 0.0f)) {
            int32_t num167 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
            int32_t j3 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16 + 1;
            if (flag2)
                num167--;
            if (flag3)
                num167++;
            (void)wg_solid_tile(sim, num167, j3);
        }
        if (flag5) {
            int32_t num168 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
            int32_t num169 = tr_f32_to_i32(proj->position.y + (float)proj->height) / 16;
            if (wg_solid_allow_bottom(sim, num168, num169) || tile_half(w, num168, num169)
                || tile_slope(w, num168, num169) > 0 || t == 200) {
                if (t == 200) {
                    proj->velocity.y = -3.1f; /* Projectile.cs 44484-44486 */
                } else {
                    num168 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
                    num169 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
                    if (flag2)
                        num168--;
                    if (flag3)
                        num168++;
                    num168 += tr_f32_to_i32(proj->velocity.x);
                    if (!wg_solid_tile(sim, num168, num169 - 1)
                        && !wg_solid_tile(sim, num168, num169 - 2))
                        proj->velocity.y = -5.1f;
                    else if (!wg_solid_tile(sim, num168, num169 - 2))
                        proj->velocity.y = -7.1f;
                    else if (wg_solid_tile(sim, num168, num169 - 5))
                        proj->velocity.y = -11.1f;
                    else if (wg_solid_tile(sim, num168, num169 - 4))
                        proj->velocity.y = -10.1f;
                    else
                        proj->velocity.y = -9.1f;
                }
                if (t == 127)
                    proj->ai[0] = 1.0f;
            }
        } else if (t == 266 && (flag2 || flag3)) {
            /* Projectile.cs 44518-44520. */
            proj->velocity.y -= 6.0f;
        }
    }
    if (proj->velocity.x > num165)
        proj->velocity.x = num165;
    if (proj->velocity.x < 0.0f - num165)
        proj->velocity.x = 0.0f - num165;
    if (proj->velocity.x < 0.0f)
        proj->direction = -1;
    if (proj->velocity.x > 0.0f)
        proj->direction = 1;
    if (proj->velocity.x > num164 && flag3)
        proj->direction = 1;
    if (proj->velocity.x < 0.0f - num164 && flag2)
        proj->direction = -1;
    if (t != 313) {
        if (proj->direction == -1)
            proj->sprite_direction = 1;
        if (proj->direction == 1)
            proj->sprite_direction = -1;
    }
    if (IN(t, 398, 956, 958, 959, 960, 994))
        proj->sprite_direction = proj->direction;
    flag16 = proj->position.x - proj->old_position.x == 0.0f;
    s_walk_flag2 = flag2;
    s_walk_flag3 = flag3;
    return walk_frames(sim, proj, pl, flag16, flag7);
}

static int pet_flag(tr_tick_player_t *pl, tr_tick_projectile_t *proj, uint8_t *flag)
{
    if (pl->dead)
        *flag = 0;
    if (*flag)
        proj->time_left = 2;
    return 0;
}

/* Self-contained flying pet blocks of AI_026 that return before the shared
 * walk / fly body: 197, the 198 group, 211, 199, 885/889. Projectile.cs
 * 42150-42955. */

static void center_on_player(tr_tick_projectile_t *proj, const tr_tick_player_t *pl)
{
    /* base.Center = player.Center. Entity.cs 75-77 and 108: integer halves. */
    float cx = pl->position.x + (float)(pl->width / 2);
    float cy = pl->position.y + (float)(pl->height / 2);

    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static int pet_far_teleport(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            const tr_tick_player_t *pl, int32_t dust_type, uint32_t site)
{
    /* The 12-dust burst then snap to the owner (Projectile.cs 42222-42235
     * and its copies). */
    int32_t k;

    for (k = 0; k < 12; k++) {
        float sx = 1.0f - rng_next_float(sim, site) * 2.0f;
        float sy = 1.0f - rng_next_float(sim, site) * 2.0f;
        int32_t ds = 6000;
        int rc = pet_dust(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                          dust_type, sx, sy, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    center_on_player(proj, pl);
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    if (sim->world.my_player == proj->owner)
        proj->net_update = 1;
    return TR_TICK_OK;
}

static int pet_solid(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    fill_ctx(sim, &ctx);
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    return tr_collision_solid_collision(&ctx, pos, proj->width, proj->height);
}

static void accel_double(tr_tick_projectile_t *proj, float tx, float ty, float a, float ya)
{
    /* The shared approach: step toward (tx, ty) by a, doubled when moving
     * the wrong way and a > 0.05f. ya is the extra Y step. */
    if (proj->velocity.x < tx) {
        proj->velocity.x += a;
        if (a > 0.05f && proj->velocity.x < 0.0f)
            proj->velocity.x += a;
    }
    if (proj->velocity.x > tx) {
        proj->velocity.x -= a;
        if (a > 0.05f && proj->velocity.x > 0.0f)
            proj->velocity.x -= a;
    }
    if (proj->velocity.y < ty) {
        proj->velocity.y += a;
        if (a > 0.05f && proj->velocity.y < 0.0f)
            proj->velocity.y += ya;
    }
    if (proj->velocity.y > ty) {
        proj->velocity.y -= a;
        if (a > 0.05f && proj->velocity.y > 0.0f)
            proj->velocity.y -= ya;
    }
}

static void accel_plain(tr_tick_projectile_t *proj, float tx, float ty, float a)
{
    /* 199 and 885/889: doubled step whenever moving the wrong way. */
    if (proj->velocity.x < tx) {
        proj->velocity.x += a;
        if (proj->velocity.x < 0.0f)
            proj->velocity.x += a;
    }
    if (proj->velocity.x > tx) {
        proj->velocity.x -= a;
        if (proj->velocity.x > 0.0f)
            proj->velocity.x -= a;
    }
    if (proj->velocity.y < ty) {
        proj->velocity.y += a;
        if (proj->velocity.y < 0.0f)
            proj->velocity.y += a;
    }
    if (proj->velocity.y > ty) {
        proj->velocity.y -= a;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y -= a;
    }
}

static void pet_land_check(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                           const tr_tick_player_t *pl, float dist, float range)
{
    if (dist < range && pl->velocity.y == 0.0f
        && proj->position.y + (float)proj->height <= pl->position.y + (float)pl->height
        && !pet_solid(sim, proj)) {
        proj->ai[0] = 0.0f;
        if (proj->velocity.y < -6.0f)
            proj->velocity.y = -6.0f;
    }
}

static int fly_197(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Baby Skeletron Head. Projectile.cs 42150-42278. */
    float num19 = 0.1f, num21, num22, num23, num24 = 3.0f;
    float vx = proj->position.x + (float)proj->width * 0.5f;
    float vy = proj->position.y + (float)proj->height * 0.5f;
    int num26;
    int rc;

    proj->tile_collide = 0;
    num21 = pl->position.x + (float)(pl->width / 2) - vx;
    num22 = pl->position.y + (float)(pl->height / 2) - vy;
    num23 = vlen(num21, num22);
    if (num23 > 500.0f)
        proj->local_ai[0] = 10000.0f;
    if (proj->local_ai[0] >= 10000.0f)
        num24 = 14.0f;
    num26 = num23 > 2000.0f;
    pet_land_check(sim, proj, pl, num23, 300.0f);
    if (num23 < 150.0f) {
        if (fabsf(proj->velocity.x) > 2.0f || fabsf(proj->velocity.y) > 2.0f) {
            proj->velocity.x *= 0.99f;
            proj->velocity.y *= 0.99f;
        }
        num19 = 0.01f;
        if (num21 < -2.0f)
            num21 = -2.0f;
        if (num21 > 2.0f)
            num21 = 2.0f;
        if (num22 < -2.0f)
            num22 = -2.0f;
        if (num22 > 2.0f)
            num22 = 2.0f;
    } else {
        if (num23 > 300.0f)
            num19 = 0.2f;
        num23 = num24 / num23;
        num21 *= num23;
        num22 *= num23;
    }
    if (num26) {
        rc = pet_far_teleport(sim, proj, pl, 26, 42225u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    accel_double(proj, num21, num22, num19, num19);
    proj->local_ai[0] += (float)tr_rng_next_max(&sim->main_rand, 10, 42260u);
    if (proj->local_ai[0] > 10000.0f) {
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = proj->velocity.x < 0.0f ? -1.0f : 1.0f;
        proj->rotation += 0.25f * proj->local_ai[1];
        if (proj->local_ai[0] > 12000.0f)
            proj->local_ai[0] = 0.0f;
    } else {
        float num29 = proj->velocity.x * 0.1f;

        proj->local_ai[1] = 0.0f;
        if (proj->rotation > num29) {
            proj->rotation -= (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.01f;
            if (proj->rotation < num29)
                proj->rotation = num29;
        }
        if (proj->rotation < num29) {
            proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.01f;
            if (proj->rotation > num29)
                proj->rotation = num29;
        }
    }
    if ((double)proj->rotation > 6.28)
        proj->rotation -= 6.28f;
    if ((double)proj->rotation < -6.28)
        proj->rotation += 6.28f;
    return TR_TICK_OK;
}

static int fly_198_group(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Baby Hornet group. Projectile.cs 42280-42554. */
    int32_t t = proj->type;
    float num30 = 0.4f, num32 = 50.0f, num33 = 400.0f, num34, num35 = 2000.0f;
    float num36, num37, num40, num41, num42 = 14.0f, v4x, v4y;
    float vx = proj->position.x + (float)proj->width * 0.5f;
    float vy = proj->position.y + (float)proj->height * 0.5f;
    int32_t num31 = 100, num45 = 3, num46 = 0, num47 = 3;
    int flag9 = 0, flag10 = 0;
    int rc;

    if (t == 380)
        num30 = 0.3f;
    if (t == 774)
        num30 = 0.3f;
    proj->tile_collide = 0;
    num34 = num33 / 2.0f;
    num36 = pl->position.x + (float)(pl->width / 2) - vx;
    num37 = pl->position.y + (float)(pl->height / 2) - vy;
    if (t == 774) {
        float num38, num39;

        num32 = 2.0f;
        num38 = (float)sin((double)((float)3.14159265358979323846 * 2.0f
                                    * ((float)pl->misc_counter / 60.0f)));
        num39 = num38 < 0.5f ? 0.0f : num38 > 1.0f ? 1.0f : (num38 - 0.5f) / (1.0f - 0.5f);
        if (vlen(num36 - (float)(70 * pl->direction), num37 - 60.0f) > 50.0f) {
            num38 = 0.0f;
            num39 = 0.0f;
        }
        num37 += -60.0f + num39 * -8.0f + num38 * 8.0f;
        num36 += (float)(70 * -pl->direction);
    } else {
        if (t != 892 && t != 894) {
            num37 += (float)tr_rng_next_range(&sim->main_rand, -10, 21, 42309u);
            num36 += (float)tr_rng_next_range(&sim->main_rand, -10, 21, 42310u);
        }
        num36 += (float)(60 * -pl->direction);
        num37 -= 60.0f;
    }
    v4x = num36;
    v4y = num37;
    num40 = vlen(num36, num37);
    num41 = num40;
    if (t == 380)
        num42 = 6.0f;
    if (t == 815 || t == 817)
        num42 = !(num40 < num33) ? 10.0f : 6.0f;
    if (t == 892 || t == 894 || t == 901)
        num42 = !(num40 < num33) ? 12.0f : 9.0f;
    if (t == 774)
        num42 = 5.0f;
    pet_land_check(sim, proj, pl, num40, (float)num31);
    if (num40 < num32) {
        if (fabsf(proj->velocity.x) > 2.0f || fabsf(proj->velocity.y) > 2.0f) {
            float m = t == 892 ? 0.95f : 0.99f;

            proj->velocity.x *= m;
            proj->velocity.y *= m;
        }
        num30 = 0.01f;
    } else {
        if (t == 892 || t == 894 || t == 901) {
            if (num40 < 100.0f)
                num30 = 0.1f;
            if (num40 > num35)
                flag9 = 1;
            else if (num40 > num33)
                num30 = 0.7f;
            else if (num40 > num34)
                num30 = 0.5f;
        } else if (t == 815 || t == 817) {
            if (num40 < 100.0f)
                num30 = 0.1f;
            if (num40 > num35)
                flag9 = 1;
            else if (t != 815 && num40 > num33)
                num30 = 0.5f;
        } else if (t == 380) {
            if (num40 < 100.0f)
                num30 = 0.1f;
            if (num40 > 300.0f)
                num30 = 0.4f;
            if (num40 > num35)
                flag9 = 1;
        } else if (t == 198 || t == 886) {
            if (num40 < 100.0f)
                num30 = 0.1f;
            if (num40 > 300.0f)
                num30 = 0.6f;
            if (num40 > num35)
                flag9 = 1;
        } else if (t == 774) {
            if (num40 < 40.0f)
                num30 = 0.1f;
            if (num40 > 300.0f)
                num30 = 0.6f;
            if (num40 > num35)
                flag9 = 1;
        }
        num40 = num42 / num40;
        num36 *= num40;
        num37 *= num40;
    }
    accel_double(proj, num36, num37, num30, num30 * 2.0f);
    if ((double)proj->velocity.x > 0.25)
        proj->direction = -1;
    else if ((double)proj->velocity.x < -0.25)
        proj->direction = 1;
    proj->sprite_direction = proj->direction;
    proj->rotation = proj->velocity.x * 0.05f;
    if (flag9) {
        int32_t num43 = 33;

        if (t == 198 || t == 886)
            num43 = 147;
        if (t == 815)
            num43 = 31;
        if (t == 817)
            num43 = 21;
        rc = pet_far_teleport(sim, proj, pl, num43, 42445u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t == 380)
        num45 = 6;
    if (t == 815) {
        num45 = 5;
        num46 = 0;
        num47 = 5;
        if (num41 > num33) {
            num46 = 6;
            num47 = 9;
        }
    }
    if (t == 817) {
        num45 = 5;
        num46 = 0;
        num47 = 2;
        flag10 = 1;
    }
    if (t == 901) {
        num45 = 4;
        num46 = 0;
        num47 = 5;
        if (num41 > num33 / 2.0f) {
            num45 = 3;
            num46 = 6;
            num47 = 11;
        }
    }
    if (t == 892) {
        num45 = 6;
        num46 = 0;
        num47 = tr_proj_sets_main_proj_frames(t) - 1;
    }
    if (t == 886 || t == 894) {
        num45 = 4;
        num46 = 0;
        num47 = tr_proj_sets_main_proj_frames(t) - 1;
    }
    if (t == 774) {
        if (vlen(pl->velocity.x, pl->velocity.y) < 2.0f && vlen(v4x, v4y) < 10.0f) {
            proj->direction = -pl->direction;
            proj->sprite_direction = proj->direction;
        }
        num45 = 6;
        if (!proj->wet) {
            num46 += 4;
            num47 += 4;
        }
        proj->rotation = proj->velocity.x * 0.05f + fabsf(proj->velocity.y * -0.05f);
    }
    if (flag10) {
        int32_t num48 = num45 * (num47 - num46) * 2;

        proj->frame_counter++;
        if (proj->frame_counter >= num48)
            proj->frame_counter = 0;
        proj->frame = proj->frame_counter / num45;
        if (proj->frame > num47)
            proj->frame = num47 + (num47 - proj->frame);
        if (proj->frame < num46)
            proj->frame = num46;
        if (proj->frame > num47)
            proj->frame = num47;
    } else if (++proj->frame_counter >= num45) {
        proj->frame_counter = 0;
        proj->frame++;
        if (proj->frame < num46 || proj->frame > num47)
            proj->frame = num46;
    }
    return TR_TICK_OK;
}

static int fly_211(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Wisp. Projectile.cs 42556-42694. */
    float num49 = 0.2f, num50 = 5.0f, num51, num52, num53;
    float vx = proj->position.x + (float)proj->width * 0.5f;
    float vy = proj->position.y + (float)proj->height * 0.5f;

    proj->tile_collide = 0;
    num51 = pl->position.x + (float)(pl->width / 2) - vx;
    num52 = pl->position.y + pl->gfx_off_y + (float)(pl->height / 2) - vy;
    if (pl->control_left)
        num51 -= 120.0f;
    else if (pl->control_right)
        num51 += 120.0f;
    if (pl->control_down) {
        num52 += 120.0f;
    } else {
        if (pl->control_up)
            num52 -= 120.0f;
        num52 -= 60.0f;
    }
    num53 = vlen(num51, num52);
    if (num53 > 1000.0f) {
        proj->position.x += num51;
        proj->position.y += num52;
    }
    if (proj->local_ai[0] == 1.0f) {
        int32_t l;

        if (num53 < 10.0f) {
            if (fabsf(pl->velocity.x) + fabsf(pl->velocity.y) < num50
                && (pl->velocity.y == 0.0f || (pl->mount.active && tr_mount_can_fly(pl))))
                proj->local_ai[0] = 0.0f;
        }
        num50 = 12.0f;
        if (num53 < num50) {
            proj->velocity.x = num51;
            proj->velocity.y = num52;
        } else {
            num53 = num50 / num53;
            proj->velocity.x = num51 * num53;
            proj->velocity.y = num52 * num53;
        }
        if ((double)proj->velocity.x > 0.5)
            proj->direction = -1;
        else if ((double)proj->velocity.x < -0.5)
            proj->direction = 1;
        proj->sprite_direction = proj->direction;
        proj->rotation -= (0.2f + fabsf(proj->velocity.x) * 0.025f) * (float)proj->direction;
        proj->frame_counter++;
        if (proj->frame_counter > 3) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame < 5)
            proj->frame = 5;
        if (proj->frame > 9)
            proj->frame = 5;
        if (pl->c_light != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_026 211 dust shader cLight=%d Projectile.cs 42622",
                                    (int)pl->c_light);
        for (l = 0; l < 2; l++) {
            int32_t ds = 6000;
            int rc = pet_dust(sim, proj->position.x + 3.0f, proj->position.y + 4.0f, 14, 14, 156,
                              0.0f, 0.0f, 0, 1.0f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.25f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (num53 > 200.0f)
        proj->local_ai[0] = 1.0f;
    if ((double)proj->velocity.x > 0.5)
        proj->direction = -1;
    else if ((double)proj->velocity.x < -0.5)
        proj->direction = 1;
    proj->sprite_direction = proj->direction;
    if (num53 < 10.0f) {
        proj->velocity.x = num51;
        proj->velocity.y = num52;
        proj->rotation = proj->velocity.x * 0.05f;
        if (num53 < num50) {
            proj->position.x += proj->velocity.x;
            proj->position.y += proj->velocity.y;
            proj->velocity.x *= 0.0f;
            proj->velocity.y *= 0.0f;
            num49 = 0.0f;
        }
        proj->direction = -pl->direction;
    }
    num53 = num50 / num53;
    num51 *= num53;
    num52 *= num53;
    if (proj->velocity.x < num51) {
        proj->velocity.x += num49;
        if (proj->velocity.x < 0.0f)
            proj->velocity.x *= 0.99f;
    }
    if (proj->velocity.x > num51) {
        proj->velocity.x -= num49;
        if (proj->velocity.x > 0.0f)
            proj->velocity.x *= 0.99f;
    }
    if (proj->velocity.y < num52) {
        proj->velocity.y += num49;
        if (proj->velocity.y < 0.0f)
            proj->velocity.y *= 0.99f;
    }
    if (proj->velocity.y > num52) {
        proj->velocity.y -= num49;
        if (proj->velocity.y > 0.0f)
            proj->velocity.y *= 0.99f;
    }
    if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f)
        proj->rotation = proj->velocity.x * 0.05f;
    proj->frame_counter++;
    if (proj->frame_counter > 3) {
        proj->frame++;
        proj->frame_counter = 0;
    }
    if (proj->frame > 4)
        proj->frame = 0;
    return TR_TICK_OK;
}

static int fly_199(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Tiki Spirit. Projectile.cs 42696-42800. */
    float num55 = 0.1f, num57, num58, num59, num60 = 4.0f, num61;
    float vx = proj->position.x + (float)proj->width * 0.5f;
    float vy = proj->position.y + (float)proj->height * 0.5f;
    int num63;
    int rc;

    proj->tile_collide = 0;
    num57 = pl->position.x + (float)(pl->width / 2) - vx;
    num58 = pl->position.y + (float)(pl->height / 2) - vy;
    num58 -= 60.0f;
    num57 -= 2.0f;
    num59 = vlen(num57, num58);
    num61 = num59;
    num63 = num59 > 2000.0f;
    pet_land_check(sim, proj, pl, num59, 200.0f);
    if (num59 < 4.0f) {
        proj->velocity.x = num57;
        proj->velocity.y = num58;
        num55 = 0.0f;
    } else {
        if (num59 > 350.0f) {
            num55 = 0.2f;
            num60 = 10.0f;
        }
        num59 = num60 / num59;
        num57 *= num59;
        num58 *= num59;
    }
    if (num63) {
        rc = pet_far_teleport(sim, proj, pl, 2, 42735u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    accel_plain(proj, num57, num58, num55);
    proj->direction = -pl->direction;
    proj->sprite_direction = 1;
    proj->rotation = proj->velocity.y * 0.05f * (float)(-proj->direction);
    if (num61 >= 50.0f) {
        proj->frame_counter++;
        if (proj->frame_counter <= 6)
            return TR_TICK_OK;
        proj->frame_counter = 0;
        if (proj->velocity.x < 0.0f) {
            if (proj->frame < 2)
                proj->frame++;
            if (proj->frame > 2)
                proj->frame--;
        } else {
            if (proj->frame < 6)
                proj->frame++;
            if (proj->frame > 6)
                proj->frame--;
        }
    } else {
        proj->frame_counter++;
        if (proj->frame_counter > 6) {
            proj->frame += proj->direction;
            proj->frame_counter = 0;
        }
        if (proj->frame > 7)
            proj->frame = 0;
        if (proj->frame < 0)
            proj->frame = 7;
    }
    return TR_TICK_OK;
}

static int fly_885(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, tr_tick_player_t *pl)
{
    /* Skeletron / Skeletron Prime pets. Projectile.cs 42803-42955. */
    int32_t t = proj->type;
    float num66 = 0.15f, num68, num69, num70, num71 = 8.0f, num72;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int32_t num67 = 150, num77 = 100;
    int num74;
    int rc;

    proj->tile_collide = 0;
    num68 = pl->position.x + (float)(pl->width / 2) - cx;
    num69 = pl->position.y + (float)(pl->height / 2) - cy;
    num69 -= 65.0f;
    num68 -= (float)(30 * pl->direction);
    num70 = vlen(num68, num69);
    num72 = num70;
    num74 = num70 > 2000.0f;
    if (num70 < (float)num67 && pl->velocity.y == 0.0f
        && proj->position.y + (float)proj->height <= pl->position.y + (float)pl->height
        && !pet_solid(sim, proj) && proj->velocity.y < -6.0f)
        proj->velocity.y = -6.0f;
    if (num70 < 10.0f) {
        proj->velocity.x *= 0.9f;
        proj->velocity.y *= 0.9f;
        if (vlen(proj->velocity.x, proj->velocity.y) < 0.5f) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
        }
        num66 = 0.0f;
    } else {
        if (num70 > (float)num67) {
            num66 = 0.2f;
            num71 = 12.0f;
        }
        num70 = num71 / num70;
        num68 *= num70;
        num69 *= num70;
    }
    if (num74) {
        rc = pet_far_teleport(sim, proj, pl, t == 889 ? 60 : 234, 42843u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    accel_plain(proj, num68, num69, num66);
    proj->direction = -pl->direction;
    proj->sprite_direction = -proj->direction;
    if (num72 >= (float)num67) {
        proj->rotation += 0.5f;
        if (proj->rotation > (float)3.14159265358979323846 * 2.0f)
            proj->rotation -= (float)3.14159265358979323846 * 2.0f;
        proj->frame = 6;
        proj->frame_counter = 0;
        if (t == 885)
            proj->local_ai[0] = 0.0f;
        if (t == 889) {
            proj->local_ai[0] += 3.0f;
            if (proj->local_ai[0] > (float)num77)
                proj->local_ai[0] = (float)num77;
        }
        return TR_TICK_OK;
    }
    proj->rotation *= 0.95f;
    if (proj->rotation < 0.05f)
        proj->rotation = 0.0f;
    proj->frame_counter++;
    if (t == 885) {
        switch (proj->frame_counter) {
        case 10: proj->local_ai[0] = 0.0f; break;
        case 20: proj->local_ai[0] = 1.0f; break;
        case 30: proj->local_ai[0] = 2.0f; break;
        case 40: proj->local_ai[0] = 1.0f; break;
        default: break;
        }
    }
    if (t == 889) {
        proj->local_ai[0] -= 3.0f;
        if (proj->local_ai[0] < 0.0f)
            proj->local_ai[0] = 0.0f;
    }
    if (proj->frame_counter % 5 == 0) {
        proj->frame++;
        if (proj->frame > 5)
            proj->frame = 0;
    }
    if (proj->frame_counter >= 40)
        proj->frame_counter = 0;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_026(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t t;
    int flag = 0;
    int flag2 = 0;
    int flag3 = 0;
    int flag7;
    int flag8;
    int num2;
    int32_t num = 85;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 26 has no sim");
    t = proj->type;
    if (!tr_projectile_style26_supported_type(t)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_026 type=%d Projectile.cs 41436", (int)t);
    }
    pl = owner_player(sim, proj);
    if (!pl)
        return fail_line(sim, 41438);
    if (!pl->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }
    /* Projectile.cs 41492-41497: pygmies leave lava by flying. */
    if (IS_PYGMY(t) && proj->lava_wet) {
        proj->ai[0] = 1.0f;
        proj->ai[1] = 0.0f;
    }
    /* Projectile.cs 41443-41500. */
    if (t == 324)
        num = 120;
    if (t == 112)
        num = 100;
    if (t == 127)
        num = 50;
    if (IN(t, 816, 821, 825, 854, 858, 859, 860, 891, 897, 899, 900, 934))
        num = 95;
    if (t == 881) {
        /* Projectile.cs 41481-41485. */
        num = 95;
        if (pl->owned_projectile_counts[881] > 0)
            num = 120;
    }
    if (IN(t, 884, 890))
        num = 80; /* Projectile.cs 41476-41479 */
    if (t == 960) {
        sim->had_active_interactible_projectile = 1; /* Projectile.cs 41488 */
        flag = 1;
    }
    flag7 = proj->ai[0] == -1.0f || proj->ai[0] == -2.0f;
    num2 = proj->ai[0] == -1.0f;
    flag8 = proj->ai[0] == -2.0f;
    /* Projectile.cs 41507-41966: the pet buff flags keep timeLeft at 2. */
    switch (t) {
    case 111: pet_flag(pl, proj, &pl->bunny); break;
    case 112: pet_flag(pl, proj, &pl->penguin); break;
    case 334: pet_flag(pl, proj, &pl->puppy); break;
    case 353: pet_flag(pl, proj, &pl->grinch); break;
    case 127: pet_flag(pl, proj, &pl->turtle); break;
    case 175: pet_flag(pl, proj, &pl->eater); break;
    case 210: pet_flag(pl, proj, &pl->sapling); break;
    case 324: pet_flag(pl, proj, &pl->c_sapling); break;
    case 313: pet_flag(pl, proj, &pl->spider); break;
    case 314: pet_flag(pl, proj, &pl->squashling); break;
    case 499: pet_flag(pl, proj, &pl->baby_face_monster); break;
    case 765: pet_flag(pl, proj, &pl->pet_flag_sugar_glider); break;
    case 319: pet_flag(pl, proj, &pl->black_cat); break;
    case 816: pet_flag(pl, proj, &pl->pet_flag_fennec_fox); break;
    case 821: pet_flag(pl, proj, &pl->pet_flag_baby_imp); break;
    case 854: pet_flag(pl, proj, &pl->pet_flag_plantero); break;
    case 858: pet_flag(pl, proj, &pl->pet_flag_dynamite_kitten); break;
    case 960: pet_flag(pl, proj, &pl->pet_flag_chester_pet); break;
    case 1003: pet_flag(pl, proj, &pl->pet_flag_spiffo); break;
    case 266: pet_flag(pl, proj, &pl->slime); break;
    case 825: pet_flag(pl, proj, &pl->pet_flag_baby_red_panda); break;
    case 859: pet_flag(pl, proj, &pl->pet_flag_baby_werewolf); break;
    case 875: pet_flag(pl, proj, &pl->pet_flag_volt_bunny); break;
    case 881: pet_flag(pl, proj, &pl->pet_flag_king_slime_pet); break;
    case 934: pet_flag(pl, proj, &pl->pet_flag_queen_slime_pet); break;
    case 956: pet_flag(pl, proj, &pl->pet_flag_bernie_pet); break;
    case 959: pet_flag(pl, proj, &pl->pet_flag_pig_pet); break;
    case 860: pet_flag(pl, proj, &pl->pet_flag_shadow_mimic); break;
    case 891: pet_flag(pl, proj, &pl->pet_flag_golem_pet); break;
    case 897: pet_flag(pl, proj, &pl->pet_flag_everscream_pet); break;
    case 899: pet_flag(pl, proj, &pl->pet_flag_martian_pet); break;
    case 884: pet_flag(pl, proj, &pl->pet_flag_brain_of_cthulhu_pet); break;
    case 890: pet_flag(pl, proj, &pl->pet_flag_plantera_pet); break;
    case 900: pet_flag(pl, proj, &pl->pet_flag_dd2_ogre_pet); break;
    case 958: pet_flag(pl, proj, &pl->pet_flag_deerclops_pet); break;
    case 994: pet_flag(pl, proj, &pl->pet_flag_junimo_pet); break;
    case 998: pet_flag(pl, proj, &pl->pet_flag_blue_chicken_pet); break;
    case 1004: pet_flag(pl, proj, &pl->pet_flag_caveling); break;
    case 200: pet_flag(pl, proj, &pl->lizard); break;
    case 208: pet_flag(pl, proj, &pl->parrot); break;
    case 209: pet_flag(pl, proj, &pl->truffle); break;
    case 236: pet_flag(pl, proj, &pl->dino); break;
    case 268: pet_flag(pl, proj, &pl->eye_spring); break;
    case 269: pet_flag(pl, proj, &pl->snowman); break;
    case 398: pet_flag(pl, proj, &pl->mini_minotaur); break;
    case 390: case 391: case 392: pet_flag(pl, proj, &pl->spider_minion); break;
    case 191: case 192: case 193: case 194:
        /* Projectile.cs 41971-41977: timeLeft = Main.rand.Next(2, 10). */
        if (pl->dead)
            pl->pygmy = 0;
        if (pl->pygmy)
            proj->time_left = tr_rng_next_range(&sim->main_rand, 2, 10, 41976u);
        break;
    case 197: pet_flag(pl, proj, &pl->skeletron); break;
    case 198: pet_flag(pl, proj, &pl->hornet); break;
    case 199: pet_flag(pl, proj, &pl->tiki); break;
    case 211: pet_flag(pl, proj, &pl->wisp); break;
    case 380: pet_flag(pl, proj, &pl->zephyrfish); break;
    case 774: pet_flag(pl, proj, &pl->pet_flag_baby_shark); break;
    case 815: pet_flag(pl, proj, &pl->pet_flag_lil_harpy); break;
    case 817: pet_flag(pl, proj, &pl->pet_flag_glittery_butterfly); break;
    case 885: pet_flag(pl, proj, &pl->pet_flag_skeletron_pet); break;
    case 886: pet_flag(pl, proj, &pl->pet_flag_queen_bee_pet); break;
    case 889: pet_flag(pl, proj, &pl->pet_flag_skeletron_prime_pet); break;
    case 892: pet_flag(pl, proj, &pl->pet_flag_duke_fishron_pet); break;
    case 894: pet_flag(pl, proj, &pl->pet_flag_moon_lord_pet); break;
    case 901: pet_flag(pl, proj, &pl->pet_flag_dd2_betsy_pet); break;
    default: break;
    }
    if (flag7)
        proj->time_left = 2;
    {
        float pcx = pl->position.x + (float)(pl->width / 2);
        float cx = proj->position.x + (float)(proj->width / 2);
        if (IS_MINION26(t)) {
            /* Projectile.cs 41998-42005. */
            int32_t num3 = 40 * (proj->minion_pos + 1) * pl->direction;

            num = 10;
            if (pcx < cx - (float)num + (float)num3)
                flag2 = 1;
            else if (pcx > cx + (float)num + (float)num3)
                flag3 = 1;
        } else if (t == 891) {
            /* Projectile.cs 42006-42014. */
            float num4 = (float)(-50 * -pl->direction);
            float num5 = pcx + num4;

            num = 30;
            if (num5 < cx - (float)num)
                flag2 = 1;
            else if (num5 > cx + (float)num)
                flag3 = 1;
        } else if (t == 960 && !flag7) {
            int32_t num6;
            float num8;
            num = 10;
            num6 = (pcx - cx > 0.0f) ? 1 : -1;
            if (pl->velocity.x != 0.0f)
                num6 = pl->direction;
            num8 = pcx + (float)(-70 * num6);
            if (num8 < cx - (float)num)
                flag2 = 1;
            else if (num8 > cx + (float)num)
                flag3 = 1;
        } else if (pcx < cx - (float)num) {
            flag2 = 1;
        } else if (pcx > cx + (float)num) {
            flag3 = 1;
        }
    }
    if (num2) {
        flag2 = 0;
        flag3 = 1;
    }
    if (flag8) {
        flag2 = 0;
        flag3 = 0;
    }
    if (t == 175)
        return ai_175(sim, proj, pl);
    /* Projectile.cs 42150-42955: flying pets that return early. */
    if (t == 197)
        return fly_197(sim, proj, pl);
    if (IN(t, 198, 380, 774, 815, 817, 886, 892, 894, 901))
        return fly_198_group(sim, proj, pl);
    if (t == 211)
        return fly_211(sim, proj, pl);
    if (t == 199)
        return fly_199(sim, proj, pl);
    if (t == 885 || t == 889)
        return fly_885(sim, proj, pl);
    /* Projectile.cs 42957-43050 (ai[1] == 0 or flag: return-to-owner check). */
    if (proj->ai[1] == 0.0f || flag) {
        int32_t num78 = 500;
        float vx7, vy7, num79, num80, num81;
        if (t == 127)
            num78 = 200;
        if (t == 208)
            num78 = 300; /* Projectile.cs 42966 */
        if (IN(t, 816, 825, 854, 858, 859, 860, 881, 884, 890, 891, 897, 900, 934))
            num78 = 400;
        if (IS_MINION26(t)) {
            /* Projectile.cs 42991-43001. */
            num78 += 40 * proj->minion_pos;
            if (proj->local_ai[0] > 0.0f)
                num78 += 500;
            if (t == 266 && proj->local_ai[0] > 0.0f)
                num78 += 100;
            if (IS_SPIDER(t) && proj->local_ai[0] > 0.0f)
                num78 += 400;
        }
        if (pl->rocket_delay2 > 0)
            proj->ai[0] = 1.0f;
        vx7 = proj->position.x + (float)proj->width * 0.5f;
        vy7 = proj->position.y + (float)proj->height * 0.5f;
        num79 = pl->position.x + (float)(pl->width / 2) - vx7;
        num80 = pl->position.y + (float)(pl->height / 2) - vy7;
        num81 = vlen(num79, num80);
        if (!flag7) {
            if (num81 > 2000.0f) {
                proj->position.x = pl->position.x + (float)(pl->width / 2) - (float)(proj->width / 2);
                proj->position.y = pl->position.y + (float)(pl->height / 2) - (float)(proj->height / 2);
            } else if (num81 > (float)num78
                       || (fabsf(num80) > 300.0f
                           && (!IS_MINION26(t) || !(proj->local_ai[0] > 0.0f)))) {
                if (t != 324) {
                    if (num80 > 0.0f && proj->velocity.y < 0.0f)
                        proj->velocity.y = 0.0f;
                    if (num80 < 0.0f && proj->velocity.y > 0.0f)
                        proj->velocity.y = 0.0f;
                }
                proj->ai[0] = 1.0f;
            }
        }
    }
    if ((t == 209 || t == 956) && proj->ai[0] != 0.0f) {
        /* Truffle: fade out, then reappear at the owner's feet.
         * Projectile.cs 43029-43050 (956's dust arm is not reachable here). */
        if (pl->velocity.y == 0.0f && proj->alpha >= 100) {
            proj->position.x = pl->position.x + (float)(pl->width / 2) - (float)(proj->width / 2);
            proj->position.y = pl->position.y + (float)pl->height - (float)proj->height;
            proj->ai[0] = 0.0f;
        } else {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            if (t == 956 && proj->alpha < 100) {
                int rc956 = bernie_dust(sim, proj);

                if (rc956 != TR_TICK_OK)
                    return rc956;
            }
            proj->alpha += 5;
            if (proj->alpha > 255)
                proj->alpha = 255;
        }
        return TR_TICK_OK;
    }
    if (proj->ai[0] != 0.0f && !flag7)
        return fly_mode(sim, proj, pl);
    return walk_mode(sim, proj, pl, flag2, flag3, flag7);
}
