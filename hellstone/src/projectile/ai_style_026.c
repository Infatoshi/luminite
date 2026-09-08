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

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style26_types[] = { 111, 112, 127, 175 };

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
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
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

static int fly_mode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                    tr_tick_player_t *pl)
{
    float num83;
    int32_t num84;
    float vector8_x;
    float vector8_y;
    float num85;
    float num91;
    float num92;
    float num94;
    float num95;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int rc;
    tr_tick_vec2_t dpos;

    /* Projectile.cs 43051-43991 for types 111, 112, 127. */
    num83 = 0.2f;
    num84 = 200;
    if (proj->type == 127)
        num84 = 100;
    proj->tile_collide = 0;
    vector8_x = proj->position.x + (float)proj->width * 0.5f;
    vector8_y = proj->position.y + (float)proj->height * 0.5f;
    num85 = pl->position.x + (float)(pl->width / 2) - vector8_x;
    num91 = pl->position.y + (float)(pl->height / 2) - vector8_y;
    if (proj->type == 127)
        num91 = pl->position.y - vector8_y;
    num92 = (float)sqrt((double)(num85 * num85 + num91 * num91));
    num94 = 10.0f;
    num95 = num92;
    if (proj->type == 111)
        num94 = 11.0f;
    if (proj->type == 127)
        num94 = 9.0f;
    fill_ctx(sim, &ctx);
    pos.x = proj->position.x;
    pos.y = proj->position.y;
    if (num92 < (float)num84 && pl->velocity.y == 0.0f
        && proj->position.y + (float)proj->height
           <= pl->position.y + (float)pl->height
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
    (void)num95;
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
    if (proj->type == 111)
        proj->frame = 7;
    if (proj->type != 313) {
        if ((double)proj->velocity.x > 0.5)
            proj->sprite_direction = -1;
        else if ((double)proj->velocity.x < -0.5)
            proj->sprite_direction = 1;
    }
    if (proj->type == 112) {
        proj->frame_counter++;
        if (proj->frame < 3) {
            proj->frame = 3;
            proj->frame_counter = 0;
        }
        if (proj->frame_counter > 3) {
            proj->frame_counter = 0;
            proj->frame++;
            if (proj->type >= 0 && proj->type < 1022
                && proj->frame >= sim->world.proj_frames[proj->type])
                proj->frame = 3;
        }
        proj->rotation = proj->velocity.x * 0.125f;
    } else if (proj->type == 127) {
        proj->frame_counter += 3;
        if (proj->frame_counter > 6) {
            proj->frame++;
            proj->frame_counter = 0;
        }
        if (proj->frame <= 5 || proj->frame > 15)
            proj->frame = 6;
        proj->rotation = proj->velocity.x * 0.1f;
    } else if (proj->sprite_direction == -1) {
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x);
    } else {
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 3.14f;
    }

    /* Projectile.cs 43915-43990. Types 111/112/127 are not in the skip
     * list at 43915. Type 127 is excluded from the default dust at 43985. */
    if (proj->type == 112) {
        if (tr_rng_next_max(&sim->main_rand, 4, 43964u) == 0) {
            /* dust type 31 vs 6; culled NewDust ignores the type. */
        }
        dpos.x = proj->position.x + (float)proj->width * 0.5f;
        dpos.y = proj->position.y + (float)proj->height * 0.5f;
        {
            float ox = (float)(12 * proj->sprite_direction);
            float oy = 4.0f;
            float c = cosf(proj->rotation);
            float s = sinf(proj->rotation);
            dpos.x += ox * c - oy * s - 5.0f;
            dpos.y += ox * s + oy * c - 5.0f;
        }
        if (dust_on_screen(sim, dpos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 43967");
        }
        rc = dust_dummy_nogravity_vel(sim, 0.2f, 0.2f, -0.2f, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type != 127) {
        dpos.x = proj->position.x + (float)(proj->width / 2) - 4.0f
            - proj->velocity.x;
        dpos.y = proj->position.y + (float)(proj->height / 2) - 4.0f
            - proj->velocity.y;
        if (dust_on_screen(sim, dpos)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 43986");
        }
        rc = dust_dummy_nogravity_vel(sim, 0.2f, 0.2f, 0.0f, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int walk_mode(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     tr_tick_player_t *pl, int flag2, int flag3)
{
    int flag4;
    int flag5;
    int flag16;
    float num164;
    float num165;
    int32_t num166;
    int32_t j2;
    int32_t num167;
    int32_t j3;
    int32_t num168;
    int32_t num169;
    int rc;
    const tr_world_t *w = &sim->ck->world;

    /* Projectile.cs 44322-46303 for types 111, 112, 127. Minion attack
     * arms (flag6 / 266 / 390-392) are skipped. */
    if (proj->ai[1] != 0.0f) {
        flag2 = 0;
        flag3 = 0;
    }
    if (proj->type == 127) {
        if ((double)proj->rotation > -0.1 && (double)proj->rotation < 0.1)
            proj->rotation = 0.0f;
        else if (proj->rotation < 0.0f)
            proj->rotation += 0.1f;
        else
            proj->rotation -= 0.1f;
    } else {
        proj->rotation = 0.0f;
    }
    proj->tile_collide = 1;
    num164 = 0.08f;
    num165 = 6.5f;
    if (proj->type == 127) {
        num165 = 2.0f;
        num164 = 0.04f;
    }
    if (proj->type == 112) {
        num165 = 6.0f;
        num164 = 0.06f;
    }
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
    flag5 = 0;
    if (flag2 || flag3) {
        num166 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
        j2 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
        if (flag2)
            num166--;
        if (flag3)
            num166++;
        num166 += tr_f32_to_i32(proj->velocity.x);
        if (wg_solid_tile(sim, num166, j2))
            flag5 = 1;
    }
    flag4 = 0;
    if (pl->position.y + (float)pl->height - 8.0f
        > proj->position.y + (float)proj->height)
        flag4 = 1;
    rc = collision_step_up(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->velocity.y == 0.0f) {
        if (!flag4 && (proj->velocity.x < 0.0f || proj->velocity.x > 0.0f)) {
            num167 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
            j3 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16 + 1;
            if (flag2)
                num167--;
            if (flag3)
                num167++;
            (void)wg_solid_tile(sim, num167, j3);
        }
        if (flag5) {
            num168 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
            num169 = tr_f32_to_i32(proj->position.y + (float)proj->height) / 16;
            if (wg_solid_allow_bottom(sim, num168, num169)
                || tile_half(w, num168, num169)
                || tile_slope(w, num168, num169) > 0) {
                /* try/catch in the oracle never fires: SolidTile catches
                 * internally and Tilemap OOB is a dummy tile. Projectile.cs 44488. */
                num168 = tr_f32_to_i32(proj->position.x + (float)(proj->width / 2)) / 16;
                num169 = tr_f32_to_i32(proj->position.y + (float)(proj->height / 2)) / 16;
                if (flag2)
                    num168--;
                if (flag3)
                    num168++;
                num168 += tr_f32_to_i32(proj->velocity.x);
                if (!wg_solid_tile(sim, num168, num169 - 1)
                    && !wg_solid_tile(sim, num168, num169 - 2)) {
                    proj->velocity.y = -5.1f;
                } else if (!wg_solid_tile(sim, num168, num169 - 2)) {
                    proj->velocity.y = -7.1f;
                } else if (wg_solid_tile(sim, num168, num169 - 5)) {
                    proj->velocity.y = -11.1f;
                } else if (wg_solid_tile(sim, num168, num169 - 4)) {
                    proj->velocity.y = -10.1f;
                } else {
                    proj->velocity.y = -9.1f;
                }
                if (proj->type == 127)
                    proj->ai[0] = 1.0f;
            }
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
    if (proj->direction == -1)
        proj->sprite_direction = 1;
    if (proj->direction == 1)
        proj->sprite_direction = -1;
    flag16 = proj->position.x - proj->old_position.x == 0.0f;
    if (proj->type == 111) {
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8
                       || (double)proj->velocity.x > 0.8) {
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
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
            proj->frame = 4;
        } else if (proj->velocity.y > 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 6;
        }
        proj->velocity.y += 0.4f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
    } else if (proj->type == 112) {
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.8
                       || (double)proj->velocity.x > 0.8) {
                proj->frame_counter += tr_f32_to_i32(fabsf(proj->velocity.x));
                proj->frame_counter++;
                if (proj->frame_counter > 6) {
                    proj->frame++;
                    proj->frame_counter = 0;
                }
                if (proj->frame >= 3)
                    proj->frame = 0;
            } else {
                proj->frame = 0;
                proj->frame_counter = 0;
            }
        } else if (proj->velocity.y != 0.0f) {
            proj->frame_counter = 0;
            proj->frame = 1;
        }
        proj->velocity.y += 0.4f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
    } else if (proj->type == 127) {
        if (proj->velocity.y == 0.0f) {
            if (flag16) {
                proj->frame = 0;
                proj->frame_counter = 0;
            } else if ((double)proj->velocity.x < -0.1
                       || (double)proj->velocity.x > 0.1) {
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
        proj->velocity.y += 0.4f;
        if (proj->velocity.y > 10.0f)
            proj->velocity.y = 10.0f;
    } else {
        return fail_line(sim, 46207);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_026(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int flag2;
    int flag3;
    int flag6;
    int flag7;
    int32_t num;
    int flag11;
    float vector7_x;
    float vector7_y;
    float num79;
    float num80;
    float num81;
    int32_t num78;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 26 has no sim");
    if (!tr_projectile_style26_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_026 type=%d Projectile.cs 41436",
                                (int)proj->type);
    }
    pl = owner_player(sim, proj);
    if (!pl)
        return fail_line(sim, 41438);
    if (!pl->active) {
        proj->active = 0;
        return TR_TICK_OK;
    }

    flag2 = 0;
    flag3 = 0;
    num = 85;
    flag6 = (proj->type >= 191 && proj->type <= 194) ? 1 : 0;
    if (proj->type == 112)
        num = 100;
    if (proj->type == 127)
        num = 50;
    if (flag6)
        return fail_line(sim, 41492);

    flag7 = (proj->ai[0] == -1.0f || proj->ai[0] == -2.0f) ? 1 : 0;
    if (proj->type == 111) {
        if (pl->dead)
            pl->bunny = 0;
        if (pl->bunny)
            proj->time_left = 2;
    }
    if (proj->type == 112) {
        if (pl->dead)
            pl->penguin = 0;
        if (pl->penguin)
            proj->time_left = 2;
    }
    if (proj->type == 127) {
        if (pl->dead)
            pl->turtle = 0;
        if (pl->turtle)
            proj->time_left = 2;
    }
    if (proj->type == 175) {
        if (pl->dead)
            pl->eater = 0;
        if (pl->eater)
            proj->time_left = 2;
    }
    if (flag7)
        proj->time_left = 2;

    if (pl->position.x + (float)(pl->width / 2)
        < proj->position.x + (float)(proj->width / 2) - (float)num)
        flag2 = 1;
    else if (pl->position.x + (float)(pl->width / 2)
             > proj->position.x + (float)(proj->width / 2) + (float)num)
        flag3 = 1;

    if (proj->ai[0] == -1.0f) {
        flag2 = 0;
        flag3 = 1;
        num = 30;
    }
    if (proj->ai[0] == -2.0f) {
        flag2 = 0;
        flag3 = 0;
    }
    (void)num;

    if (proj->type == 175)
        return ai_175(sim, proj, pl);

    flag11 = (proj->ai[1] == 0.0f) ? 1 : 0;
    if (flag11) {
        num78 = 500;
        if (proj->type == 127)
            num78 = 200;
        if (pl->rocket_delay2 > 0)
            proj->ai[0] = 1.0f;
        vector7_x = proj->position.x + (float)proj->width * 0.5f;
        vector7_y = proj->position.y + (float)proj->height * 0.5f;
        num79 = pl->position.x + (float)(pl->width / 2) - vector7_x;
        num80 = pl->position.y + (float)(pl->height / 2) - vector7_y;
        num81 = (float)sqrt((double)(num79 * num79 + num80 * num80));
        if (!flag7) {
            if (num81 > 2000.0f) {
                proj->position.x = pl->position.x + (float)(pl->width / 2)
                    - (float)(proj->width / 2);
                proj->position.y = pl->position.y + (float)(pl->height / 2)
                    - (float)(proj->height / 2);
            } else if (num81 > (float)num78 || fabsf(num80) > 300.0f) {
                if (num80 > 0.0f && proj->velocity.y < 0.0f)
                    proj->velocity.y = 0.0f;
                if (num80 < 0.0f && proj->velocity.y > 0.0f)
                    proj->velocity.y = 0.0f;
                proj->ai[0] = 1.0f;
            }
        }
    }

    if (proj->ai[0] != 0.0f && !flag7)
        return fly_mode(sim, proj, pl);
    return walk_mode(sim, proj, pl, flag2, flag3);
}
