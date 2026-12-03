#include <string.h>
#include "terraria/collision_tile.h"

#include "terraria/numeric.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <stddef.h>

#include "collision_tile_tables.inc"

enum {
    TR_LIQUID_HONEY = 2
};

static int32_t cs_clamp_i32(int32_t value, int32_t minv, int32_t maxv)
{
    if (value > maxv)
        return maxv;
    if (value < minv)
        return minv;
    return value;
}

static int32_t f32_to_i32(float x)
{
    return tr_f32_to_i32(x);
}

static int tile_in(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    const tr_world_t *w;

    if (ctx == NULL || ctx->world == NULL)
        return 0;
    w = ctx->world;
    if (w->tile_type == NULL || w->state == NULL || w->liquid == NULL)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return (ctx->world->state[tid(ctx->world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return (ctx->world->state[tid(ctx->world, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static uint8_t tile_slope(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    uint32_t bits;

    if (!tile_in(ctx, x, y))
        return 0;
    bits = ctx->world->state[tid(ctx->world, x, y)].bits;
    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tile_half(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return (ctx->world->state[tid(ctx->world, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint16_t tile_type(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return ctx->world->tile_type[tid(ctx->world, x, y)];
}

static int16_t tile_frame_x(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return ctx->world->state[tid(ctx->world, x, y)].frame_x;
}

static int16_t tile_frame_y(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return ctx->world->state[tid(ctx->world, x, y)].frame_y;
}

static uint8_t tile_liquid(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return ctx->world->liquid[tid(ctx->world, x, y)].amount;
}

static uint8_t tile_liquid_type(const tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!tile_in(ctx, x, y))
        return 0;
    return (uint8_t)(ctx->world->liquid[tid(ctx->world, x, y)].flags & 3u);
}

/* Tile (x, y)'s state and type in one read, for a loop body that tests
 * several of their fields (the accessors above each read again: on the GPU
 * every read is a lookup in the world's changed-tile table). 0 outside the
 * world. */
static int tile_get(const tr_collision_ctx_t *ctx, int32_t x, int32_t y, tr_tile_state_t *st, uint16_t *type)
{
    size_t id;

    if (!tile_in(ctx, x, y))
        return 0;
    id = tid(ctx->world, x, y);
    *st = ctx->world->state[id];
    *type = ctx->world->tile_type[id];
    return 1;
}

static uint8_t state_slope(uint32_t bits)
{
    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static int tbl_solid(int32_t type)
{
    return tr_worldgen_tbl_solid(type);
}

static int tbl_solid_top(int32_t type)
{
    return tr_worldgen_tbl_solid_top(type);
}

/* Runtime Main.tileSolid / tileSolidTop copied at tick-sim load. The
 * worldgen dump differs from them (gemsparks 255-268, 435-439), and
 * Collision.cs always reads the live tables. */
/* Process-wide by design: every sim load copies the live tables here
 * (tr_collision_set_live_tables); sims of one process share the same
 * game data. */
static uint8_t s_live_solid[699];
static uint8_t s_live_solid_top[699];
static int s_live_set;

void tr_collision_set_live_tables(const uint8_t *solid, const uint8_t *solid_top)
{
    if (!solid || !solid_top) {
        s_live_set = 0;
        return;
    }
    memcpy(s_live_solid, solid, sizeof(s_live_solid));
    memcpy(s_live_solid_top, solid_top, sizeof(s_live_solid_top));
    s_live_set = 1;
}

static inline int ctx_solid(const tr_collision_ctx_t *ctx, int32_t type)
{
    if (ctx->tile_solid && type >= 0 && type < 699)
        return ctx->tile_solid[type] != 0;
    if (s_live_set && type >= 0 && type < 699)
        return s_live_solid[type] != 0;
    return tbl_solid(type);
}

static inline int ctx_solid_top(const tr_collision_ctx_t *ctx, int32_t type)
{
    if (ctx->tile_solid_top && type >= 0 && type < 699)
        return ctx->tile_solid_top[type] != 0;
    if (s_live_set && type >= 0 && type < 699)
        return s_live_solid_top[type] != 0;
    return tbl_solid_top(type);
}

int tr_collision_tbl_platform(int32_t type)
{
    if (type < 0 || type >= TR_TILE_ID_COUNT_QUERY)
        return 0;
    return k_tile_platforms[type] != 0;
}

int tr_collision_tbl_pressure_plate(int32_t type)
{
    if (type < 0 || type >= TR_TILE_ID_COUNT_QUERY)
        return -1;
    return (int)k_tile_pressure_plate[type];
}

static int vec2_ne(tr_vec2_t a, tr_vec2_t b)
{
    return (a.x != b.x) || (a.y != b.y);
}

static int vec4_ne(tr_vec4_t a, tr_vec4_t b)
{
    return (a.x != b.x) || (a.y != b.y) || (a.z != b.z) || (a.w != b.w);
}

static int aabb_overlap(float ax, float ay, float aw, float ah,
                        float bx, float by, float bw, float bh)
{
    return (ax + aw > bx) && (ax < bx + bw) && (ay + ah > by) && (ay < by + bh);
}

static void kill_tile_clear(tr_collision_ctx_t *ctx, int32_t x, int32_t y)
{
    size_t id;

    if (!tile_in(ctx, x, y))
        return;
    if (!tile_active(ctx, x, y))
        return;
    id = tid(ctx->world, x, y);
    ctx->world->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    if (r1x > r2x + r2w || r1y > r2y + r2h || r1x + r1w < r2x || r1y + r1h < r2y)
        return 0;
    return 1;
}

tr_vec2_t tr_collision_tile_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                      tr_vec2_t vel, int32_t width, int32_t height,
                                      int fall_through, int fall2, int32_t grav_dir)
{
    tr_vec2_t result = vel;
    tr_vec2_t vector = vel;
    tr_vec2_t vector2;
    tr_vec2_t vector3 = pos;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t num5;
    float num6;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    ctx->up = 0;
    ctx->down = 0;
    vector2.x = pos.x + vel.x;
    vector2.y = pos.y + vel.y;
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num5 = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    num6 = (float)((value4 + 3) * 16);
    int fast_world = (ctx->world && ctx->world->state && ctx->world->tile_type
                      && value2 <= ctx->world->width && value4 <= ctx->world->height);
    for (i = num5; i < value2; i++) {
        size_t col_base = fast_world ? (size_t)i * (size_t)ctx->world->height : 0;
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num7;
            int flag;
            int flag2;
            uint8_t sl;
            tr_tile_state_t st;
            uint16_t tt;

            if (fast_world) {
                size_t id = col_base + (size_t)j;
                st = ctx->world->state[id];
                if ((st.bits & (TR_STATE_ACTIVE | TR_STATE_ACTUATED)) != TR_STATE_ACTIVE)
                    continue;
                tt = ctx->world->tile_type[id];
            } else {
                if (!tile_get(ctx, i, j, &st, &tt) || !(st.bits & TR_STATE_ACTIVE) || (st.bits & TR_STATE_ACTUATED))
                    continue;
            }
            type = (int32_t)tt;
            if (!ctx_solid(ctx, type) && (!ctx_solid_top(ctx, type) || st.frame_y != 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num7 = 16;
            if (st.bits & TR_STATE_HALF_BLOCK) {
                vy += 8.0f;
                num7 -= 8;
            }
            if (!aabb_overlap(vector2.x, vector2.y, fw, fh, vx, vy, 16.0f, (float)num7))
                continue;
            flag = 0;
            flag2 = 0;
            sl = state_slope(st.bits);
            if (sl > 2) {
                if (sl == 3 && vector3.y + fabsf(vel.x) >= vy && vector3.x >= vx)
                    flag2 = 1;
                if (sl == 4 && vector3.y + fabsf(vel.x) >= vy && vector3.x + fw <= vx + 16.0f)
                    flag2 = 1;
            } else if (sl > 0) {
                flag = 1;
                if (sl == 1 && vector3.y + fh - fabsf(vel.x) <= vy + (float)num7 && vector3.x >= vx)
                    flag2 = 1;
                if (sl == 2 && vector3.y + fh - fabsf(vel.x) <= vy + (float)num7 && vector3.x + fw <= vx + 16.0f)
                    flag2 = 1;
            }
            if (flag2)
                continue;
            if (vector3.y + fh <= vy) {
                ctx->down = 1;
                if ((!(ctx_solid_top(ctx, type) && fall_through) || !(vel.y <= 1.0f || fall2)) && num6 > vy) {
                    num3 = i;
                    num4 = j;
                    if (num7 < 16)
                        num4++;
                    if (num3 != num && !flag) {
                        result.y = vy - (vector3.y + fh) + ((grav_dir == -1) ? (-0.01f) : 0.0f);
                        num6 = vy;
                    }
                }
            } else if (vector3.x + fw <= vx && !ctx_solid_top(ctx, type)) {
                if (i < 1 || (tile_slope(ctx, i - 1, j) != 2 && tile_slope(ctx, i - 1, j) != 4)) {
                    num = i;
                    num2 = j;
                    if (num2 != num4)
                        result.x = vx - (vector3.x + fw);
                    if (num3 == num)
                        result.y = vector.y;
                }
            } else if (vector3.x >= vx + 16.0f && !ctx_solid_top(ctx, type)) {
                if (tile_slope(ctx, i + 1, j) != 1 && tile_slope(ctx, i + 1, j) != 3) {
                    num = i;
                    num2 = j;
                    if (num2 != num4)
                        result.x = vx + 16.0f - vector3.x;
                    if (num3 == num)
                        result.y = vector.y;
                }
            } else if (vector3.y >= vy + (float)num7 && !ctx_solid_top(ctx, type)) {
                ctx->up = 1;
                num3 = i;
                num4 = j;
                result.y = vy + (float)num7 - vector3.y + ((grav_dir == 1) ? 0.01f : 0.0f);
                if (num4 == num2)
                    result.x = vector.x;
            }
        }
    }
    return result;
}

tr_vec2_t tr_collision_no_slope_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                          tr_vec2_t vel, int32_t width, int32_t height,
                                          int fall_through, int fall2)
{
    /* Collision.noSlopeCollision. Collision.cs 1509-1591. */
    tr_vec2_t result = vel;
    tr_vec2_t vector = vel;
    tr_vec2_t vector2;
    tr_vec2_t vector3 = pos;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t num5;
    float num6;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    ctx->up = 0;
    ctx->down = 0;
    vector2.x = pos.x + vel.x;
    vector2.y = pos.y + vel.y;
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num5 = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    num6 = (float)((value4 + 3) * 16);
    for (i = num5; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num7;

            if (!tile_in(ctx, i, j) || !tile_active(ctx, i, j))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            if (!ctx_solid(ctx, type) && (!ctx_solid_top(ctx, type) || tile_frame_y(ctx, i, j) != 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num7 = 16;
            if (tile_half(ctx, i, j)) {
                vy += 8.0f;
                num7 -= 8;
            }
            if (!aabb_overlap(vector2.x, vector2.y, fw, fh, vx, vy, 16.0f, (float)num7))
                continue;
            if (vector3.y + fh <= vy) {
                ctx->down = 1;
                if ((!(ctx_solid_top(ctx, type) && fall_through) || !(vel.y <= 1.0f || fall2))
                    && num6 > vy) {
                    num3 = i;
                    num4 = j;
                    if (num7 < 16)
                        num4++;
                    if (num3 != num) {
                        result.y = vy - (vector3.y + fh);
                        num6 = vy;
                    }
                }
            } else if (vector3.x + fw <= vx && !ctx_solid_top(ctx, type)) {
                num = i;
                num2 = j;
                if (num2 != num4)
                    result.x = vx - (vector3.x + fw);
                if (num3 == num)
                    result.y = vector.y;
            } else if (vector3.x >= vx + 16.0f && !ctx_solid_top(ctx, type)) {
                num = i;
                num2 = j;
                if (num2 != num4)
                    result.x = vx + 16.0f - vector3.x;
                if (num3 == num)
                    result.y = vector.y;
            } else if (vector3.y >= vy + (float)num7 && !ctx_solid_top(ctx, type)) {
                ctx->up = 1;
                num3 = i;
                num4 = j;
                result.y = vy + (float)num7 - vector3.y + 0.01f;
                if (num4 == num2)
                    result.x = vector.x;
            }
        }
    }
    return result;
}

tr_vec2_t tr_collision_advanced_tile_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                               tr_vec2_t vel, int32_t width, int32_t height,
                                               int fall_through, int fall2, int32_t grav_dir,
                                               int (*forced_ignored)(int32_t type))
{
    /* Collision.AdvancedTileCollision. Collision.cs 2986-3099. Same as
     * TileCollision plus forcedIgnoredTiles[tile.type]. */
    tr_vec2_t result = vel;
    tr_vec2_t vector = vel;
    tr_vec2_t vector2;
    tr_vec2_t vector3 = pos;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t num5;
    float num6;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    ctx->up = 0;
    ctx->down = 0;
    vector2.x = pos.x + vel.x;
    vector2.y = pos.y + vel.y;
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num5 = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    num6 = (float)((value4 + 3) * 16);
    for (i = num5; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num7;
            int flag;
            int flag2;
            uint8_t sl;

            if (!tile_in(ctx, i, j) || !tile_active(ctx, i, j) || tile_actuated(ctx, i, j))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            if (forced_ignored && forced_ignored(type))
                continue;
            if (!ctx_solid(ctx, type) && (!ctx_solid_top(ctx, type) || tile_frame_y(ctx, i, j) != 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num7 = 16;
            if (tile_half(ctx, i, j)) {
                vy += 8.0f;
                num7 -= 8;
            }
            if (!aabb_overlap(vector2.x, vector2.y, fw, fh, vx, vy, 16.0f, (float)num7))
                continue;
            flag = 0;
            flag2 = 0;
            sl = tile_slope(ctx, i, j);
            if (sl > 2) {
                if (sl == 3 && vector3.y + fabsf(vel.x) >= vy && vector3.x >= vx)
                    flag2 = 1;
                if (sl == 4 && vector3.y + fabsf(vel.x) >= vy && vector3.x + fw <= vx + 16.0f)
                    flag2 = 1;
            } else if (sl > 0) {
                flag = 1;
                if (sl == 1 && vector3.y + fh - fabsf(vel.x) <= vy + (float)num7 && vector3.x >= vx)
                    flag2 = 1;
                if (sl == 2 && vector3.y + fh - fabsf(vel.x) <= vy + (float)num7 && vector3.x + fw <= vx + 16.0f)
                    flag2 = 1;
            }
            if (flag2)
                continue;
            if (vector3.y + fh <= vy) {
                ctx->down = 1;
                if ((!(ctx_solid_top(ctx, type) && fall_through) || !(vel.y <= 1.0f || fall2)) && num6 > vy) {
                    num3 = i;
                    num4 = j;
                    if (num7 < 16)
                        num4++;
                    if (num3 != num && !flag) {
                        result.y = vy - (vector3.y + fh) + ((grav_dir == -1) ? (-0.01f) : 0.0f);
                        num6 = vy;
                    }
                }
            } else if (vector3.x + fw <= vx && !ctx_solid_top(ctx, type)) {
                if (i < 1 || (tile_slope(ctx, i - 1, j) != 2 && tile_slope(ctx, i - 1, j) != 4)) {
                    num = i;
                    num2 = j;
                    if (num2 != num4)
                        result.x = vx - (vector3.x + fw);
                    if (num3 == num)
                        result.y = vector.y;
                }
            } else if (vector3.x >= vx + 16.0f && !ctx_solid_top(ctx, type)) {
                if (tile_slope(ctx, i + 1, j) != 1 && tile_slope(ctx, i + 1, j) != 3) {
                    num = i;
                    num2 = j;
                    if (num2 != num4)
                        result.x = vx + 16.0f - vector3.x;
                    if (num3 == num)
                        result.y = vector.y;
                }
            } else if (vector3.y >= vy + (float)num7 && !ctx_solid_top(ctx, type)) {
                ctx->up = 1;
                num3 = i;
                num4 = j;
                result.y = vy + (float)num7 - vector3.y + ((grav_dir == 1) ? 0.01f : 0.0f);
                if (num4 == num2)
                    result.x = vector.x;
            }
        }
    }
    return result;
}

/* Collision.SolidCollision(Position, Width, Height). Collision.cs 1840-1869. */
int tr_collision_solid_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                 int32_t width, int32_t height)
{
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    for (i = num; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num2;

            if (!tile_in(ctx, i, j) || tile_actuated(ctx, i, j) || !tile_active(ctx, i, j))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            if (!ctx_solid(ctx, type) || ctx_solid_top(ctx, type))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num2 = 16;
            if (tile_half(ctx, i, j)) {
                vy += 8.0f;
                num2 -= 8;
            }
            if (pos.x + fw > vx && pos.x < vx + 16.0f && pos.y + fh > vy && pos.y < vy + (float)num2)
                return 1;
        }
    }
    return 0;
}

int tr_collision_solid_collision_top(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                     int32_t width, int32_t height, int accept_top)
{
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    /* Collision.SolidCollision 4-arg. Collision.cs 1871-1908. */
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    for (i = num; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num2;
            int flag;

            if (!tile_in(ctx, i, j) || !tile_active(ctx, i, j) || tile_actuated(ctx, i, j))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            flag = ctx_solid(ctx, type) && !ctx_solid_top(ctx, type);
            if (accept_top)
                flag = flag || (ctx_solid_top(ctx, type) && tile_frame_y(ctx, i, j) == 0);
            if (!flag)
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num2 = 16;
            if (tile_half(ctx, i, j)) {
                vy += 8.0f;
                num2 -= 8;
            }
            if (pos.x + fw > vx && pos.x < vx + 16.0f && pos.y + fh > vy && pos.y < vy + (float)num2)
                return 1;
        }
    }
    return 0;
}

int tr_collision_wet_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                               int32_t width, int32_t height)
{
    tr_vec2_t vector;
    int32_t num;
    int32_t num2;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num3;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    ctx->honey = 0;
    ctx->shimmer = 0;
    vector.x = pos.x + (float)(width / 2);
    vector.y = pos.y + (float)(height / 2);
    num = 10;
    num2 = height / 2;
    if (num > width)
        num = width;
    if (num2 > height)
        num2 = height;
    vector.x = vector.x - (float)(num / 2);
    vector.y = vector.y - (float)(num2 / 2);
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num3 = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    for (i = num3; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            float vx;
            float vy;
            int32_t num4;
            float num5;
            uint8_t lt;

            if (!tile_in(ctx, i, j))
                continue;
            if (tile_liquid(ctx, i, j) > 0) {
                vx = (float)(i * 16);
                vy = (float)(j * 16);
                num4 = 16;
                num5 = (float)(256 - (int32_t)tile_liquid(ctx, i, j));
                num5 /= 32.0f;
                vy += num5 * 2.0f;
                num4 -= f32_to_i32(num5 * 2.0f);
                if (vector.x + (float)num > vx && vector.x < vx + 16.0f
                    && vector.y + (float)num2 > vy && vector.y < vy + (float)num4) {
                    lt = tile_liquid_type(ctx, i, j);
                    if (lt == (uint8_t)TR_LIQUID_HONEY)
                        ctx->honey = 1;
                    if (lt == (uint8_t)TR_LIQUID_SHIMMER)
                        ctx->shimmer = 1;
                    return 1;
                }
            } else {
                if (!tile_active(ctx, i, j) || tile_slope(ctx, i, j) == 0 || j <= 0
                    || !tile_in(ctx, i, j - 1) || tile_liquid(ctx, i, j - 1) <= 0)
                    continue;
                vx = (float)(i * 16);
                vy = (float)(j * 16);
                if (vector.x + (float)num > vx && vector.x < vx + 16.0f
                    && vector.y + (float)num2 > vy && vector.y < vy + 16.0f) {
                    lt = tile_liquid_type(ctx, i, j - 1);
                    if (lt == (uint8_t)TR_LIQUID_HONEY)
                        ctx->honey = 1;
                    else if (lt == (uint8_t)TR_LIQUID_SHIMMER)
                        ctx->shimmer = 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}

int tr_collision_lava_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                int32_t width, int32_t height)
{
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    for (i = num; i < value2; i++) {
        for (j = value3; j < value4; j++) {
            float vx;
            float vy;
            int32_t num2;
            float num3;

            if (!tile_in(ctx, i, j) || tile_liquid(ctx, i, j) <= 0
                || tile_liquid_type(ctx, i, j) != (uint8_t)TR_LIQUID_LAVA)
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num2 = 16;
            num3 = (float)(256 - (int32_t)tile_liquid(ctx, i, j));
            num3 /= 32.0f;
            vy += num3 * 2.0f;
            num2 -= f32_to_i32(num3 * 2.0f);
            if (pos.x + fw > vx && pos.x < vx + 16.0f && pos.y + fh > vy && pos.y < vy + (float)num2)
                return 1;
        }
    }
    return 0;
}

tr_vec4_t tr_collision_slope_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                       tr_vec2_t vel, int32_t width, int32_t height,
                                       float gravity, int fall)
{
    int array[5];
    float y;
    float y2;
    tr_vec2_t vector = pos;
    tr_vec2_t vector2 = pos;
    tr_vec2_t vector3 = vel;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;
    tr_vec2_t position;
    tr_vec2_t velocity;
    tr_vec2_t vector5;
    tr_vec4_t outv;

    (void)gravity;
    ctx->stair = 0;
    ctx->stair_fall = 0;
    array[0] = 0;
    array[1] = 0;
    array[2] = 0;
    array[3] = 0;
    array[4] = 0;
    y = pos.y;
    y2 = pos.y;
    ctx->sloping = 0;
    value = f32_to_i32(pos.x / 16.0f) - 1;
    value2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    value3 = f32_to_i32(pos.y / 16.0f) - 1;
    value4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    num = cs_clamp_i32(value, 0, ctx->max_tiles_x - 1);
    value2 = cs_clamp_i32(value2, 0, ctx->max_tiles_x - 1);
    value3 = cs_clamp_i32(value3, 0, ctx->max_tiles_y - 1);
    value4 = cs_clamp_i32(value4, 0, ctx->max_tiles_y - 1);
    int fast_world = (ctx->world && ctx->world->state && ctx->world->tile_type
                      && value2 <= ctx->world->width && value4 <= ctx->world->height);
    for (i = num; i < value2; i++) {
        size_t col_base = fast_world ? (size_t)i * (size_t)ctx->world->height : 0;
        for (j = value3; j < value4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num2;
            int flag;
            int flag2;
            int32_t num3;
            float num4;
            tr_tile_state_t st;
            uint16_t tt;

            if (fast_world) {
                size_t id = col_base + (size_t)j;
                st = ctx->world->state[id];
                if ((st.bits & (TR_STATE_ACTIVE | TR_STATE_ACTUATED)) != TR_STATE_ACTIVE)
                    continue;
                tt = ctx->world->tile_type[id];
            } else {
                if (!tile_get(ctx, i, j, &st, &tt) || !(st.bits & TR_STATE_ACTIVE) || (st.bits & TR_STATE_ACTUATED))
                    continue;
            }
            type = (int32_t)tt;
            if (!ctx_solid(ctx, type) && (!ctx_solid_top(ctx, type) || st.frame_y != 0))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num2 = 16;
            if (st.bits & TR_STATE_HALF_BLOCK) {
                vy += 8.0f;
                num2 -= 8;
            }
            if (!aabb_overlap(pos.x, pos.y, fw, fh, vx, vy, 16.0f, (float)num2))
                continue;
            flag = 1;
            if (tr_collision_tbl_platform(type)) {
                if (vel.y < 0.0f)
                    flag = 0;
                if (pos.y + fh < (float)(j * 16)
                    || pos.y + fh - (1.0f + fabsf(vel.x)) > (float)(j * 16 + 16))
                    flag = 0;
                if (((state_slope(st.bits) == 1 && vel.x >= 0.0f)
                     || (state_slope(st.bits) == 2 && vel.x <= 0.0f))
                    && (pos.y + fh) / 16.0f - 1.0f == (float)j)
                    flag = 0;
            }
            if (!flag)
                continue;
            flag2 = 0;
            if (fall && tr_collision_tbl_platform(type))
                flag2 = 1;
            num3 = (int32_t)state_slope(st.bits);
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            if (!aabb_overlap(pos.x, pos.y, fw, fh, vx, vy, 16.0f, 16.0f))
                continue;
            num4 = 0.0f;
            if (num3 == 3 || num3 == 4) {
                if (num3 == 3)
                    num4 = pos.x - vx;
                if (num3 == 4)
                    num4 = vx + 16.0f - (pos.x + fw);
                if (num4 >= 0.0f) {
                    if (pos.y <= vy + 16.0f - num4) {
                        float num5 = vy + 16.0f - vector.y - num4;
                        if (pos.y + num5 > y2) {
                            vector2.y = pos.y + num5;
                            y2 = vector2.y;
                            if (vector3.y < 0.0101f)
                                vector3.y = 0.0101f;
                            array[num3] = 1;
                        }
                    }
                } else if (pos.y > vy) {
                    float num6s = vy + 16.0f;
                    if (vector2.y < num6s) {
                        vector2.y = num6s;
                        if (vector3.y < 0.0101f)
                            vector3.y = 0.0101f;
                    }
                }
            }
            if (num3 != 1 && num3 != 2)
                continue;
            if (num3 == 1)
                num4 = pos.x - vx;
            if (num3 == 2)
                num4 = vx + 16.0f - (pos.x + fw);
            if (num4 >= 0.0f) {
                if (!(pos.y + fh >= vy + num4))
                    continue;
                {
                    float num7 = vy - (vector.y + fh) + num4;
                    if (!(pos.y + num7 < y))
                        continue;
                    if (flag2) {
                        ctx->stair_fall = 1;
                        continue;
                    }
                    if (tr_collision_tbl_platform(type))
                        ctx->stair = 1;
                    else
                        ctx->stair = 0;
                    vector2.y = pos.y + num7;
                    y = vector2.y;
                    if (vector3.y > 0.0f)
                        vector3.y = 0.0f;
                    array[num3] = 1;
                    continue;
                }
            }
            if (tr_collision_tbl_platform(type)
                && !(pos.y + fh - 4.0f - fabsf(vel.x) <= vy)) {
                if (flag2)
                    ctx->stair_fall = 1;
                continue;
            }
            {
                float num8 = vy - fh;
                if (!(vector2.y > num8))
                    continue;
                if (flag2) {
                    ctx->stair_fall = 1;
                    continue;
                }
                if (tr_collision_tbl_platform(type))
                    ctx->stair = 1;
                else
                    ctx->stair = 0;
                vector2.y = num8;
                if (vector3.y > 0.0f)
                    vector3.y = 0.0f;
            }
        }
    }
    position = pos;
    velocity.x = vector2.x - pos.x;
    velocity.y = vector2.y - pos.y;
    vector5 = tr_collision_tile_collision(ctx, position, velocity, width, height, 0, 0, 1);
    if (vector5.y > velocity.y) {
        float num9 = velocity.y - vector5.y;
        vector2.y = pos.y + vector5.y;
        if (array[1])
            vector2.x = pos.x - num9;
        if (array[2])
            vector2.x = pos.x + num9;
        vector3.x = 0.0f;
        vector3.y = 0.0f;
        ctx->up = 0;
    } else if (vector5.y < velocity.y) {
        float num10 = vector5.y - velocity.y;
        vector2.y = pos.y + vector5.y;
        if (array[3])
            vector2.x = pos.x - num10;
        if (array[4])
            vector2.x = pos.x + num10;
        vector3.x = 0.0f;
        vector3.y = 0.0f;
    }
    outv.x = vector2.x;
    outv.y = vector2.y;
    outv.z = vector3.x;
    outv.w = vector3.y;
    return outv;
}

int tr_collision_is_clear_spot_test(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                    float test_magnitude, int32_t width,
                                    int32_t height, int fall_through, int fall2,
                                    int32_t grav_dir, int check_cardinals,
                                    int check_slopes)
{
    if (check_cardinals) {
        tr_vec2_t vector;
        tr_vec2_t from;
        tr_vec2_t got;

        vector.x = test_magnitude;
        vector.y = 0.0f;
        from.x = pos.x - vector.x;
        from.y = pos.y - vector.y;
        got = tr_collision_tile_collision(ctx, from, vector, width, height, fall_through, fall2,
                                          grav_dir);
        if (vec2_ne(got, vector))
            return 0;
        vector.x = -test_magnitude;
        vector.y = 0.0f;
        from.x = pos.x - vector.x;
        from.y = pos.y - vector.y;
        got = tr_collision_tile_collision(ctx, from, vector, width, height, fall_through, fall2,
                                          grav_dir);
        if (vec2_ne(got, vector))
            return 0;
        vector.x = 0.0f;
        vector.y = test_magnitude;
        from.x = pos.x - vector.x;
        from.y = pos.y - vector.y;
        got = tr_collision_tile_collision(ctx, from, vector, width, height, fall_through, fall2,
                                          grav_dir);
        if (vec2_ne(got, vector))
            return 0;
        vector.x = 0.0f;
        vector.y = -test_magnitude;
        from.x = pos.x - vector.x;
        from.y = pos.y - vector.y;
        got = tr_collision_tile_collision(ctx, from, vector, width, height, fall_through, fall2,
                                          grav_dir);
        if (vec2_ne(got, vector))
            return 0;
    }
    if (check_slopes) {
        tr_vec2_t vector;
        tr_vec4_t vector2;
        tr_vec4_t got;
        float g = (float)grav_dir;

        vector.x = test_magnitude;
        vector.y = 0.0f;
        vector2.x = pos.x;
        vector2.y = pos.y;
        vector2.z = test_magnitude;
        vector2.w = 0.0f;
        got = tr_collision_slope_collision(ctx, pos, vector, width, height, g, fall_through);
        if (vec4_ne(got, vector2))
            return 0;
        vector.x = -test_magnitude;
        vector.y = 0.0f;
        vector2.x = pos.x;
        vector2.y = pos.y;
        vector2.z = 0.0f - test_magnitude;
        vector2.w = 0.0f;
        got = tr_collision_slope_collision(ctx, pos, vector, width, height, g, fall_through);
        if (vec4_ne(got, vector2))
            return 0;
        vector.x = 0.0f;
        vector.y = test_magnitude;
        vector2.x = pos.x;
        vector2.y = pos.y;
        vector2.z = 0.0f;
        vector2.w = test_magnitude;
        got = tr_collision_slope_collision(ctx, pos, vector, width, height, g, fall_through);
        if (vec4_ne(got, vector2))
            return 0;
        vector.x = 0.0f;
        vector.y = -test_magnitude;
        vector2.x = pos.x;
        vector2.y = pos.y;
        vector2.z = 0.0f;
        vector2.w = 0.0f - test_magnitude;
        got = tr_collision_slope_collision(ctx, pos, vector, width, height, g, fall_through);
        if (vec4_ne(got, vector2))
            return 0;
    }
    return 1;
}

/* Collision.AnyCollision. Collision.cs 2020-2098. */
tr_vec2_t tr_collision_any_collision(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                                     tr_vec2_t vel, int32_t width, int32_t height,
                                     int even_actuated)
{
    tr_vec2_t result = vel;
    tr_vec2_t vector = vel;
    tr_vec2_t vector2;
    tr_vec2_t vector3 = pos;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5 = -1;
    int32_t num6 = -1;
    int32_t num7 = -1;
    int32_t num8 = -1;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    vector2.x = pos.x + vel.x;
    vector2.y = pos.y + vel.y;
    num = f32_to_i32(pos.x / 16.0f) - 1;
    num2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = f32_to_i32(pos.y / 16.0f) - 1;
    num4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > ctx->max_tiles_x)
        num2 = ctx->max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > ctx->max_tiles_y)
        num4 = ctx->max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            float vx;
            float vy;
            int32_t num9;

            if (!tile_in(ctx, i, j) || !tile_active(ctx, i, j)
                || (!even_actuated && tile_actuated(ctx, i, j)))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16);
            num9 = 16;
            if (tile_half(ctx, i, j)) {
                vy += 8.0f;
                num9 -= 8;
            }
            if (!aabb_overlap(vector2.x, vector2.y, fw, fh, vx, vy, 16.0f, (float)num9))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            if (vector3.y + fh <= vy) {
                num7 = i;
                num8 = j;
                if (num7 != num5)
                    result.y = vy - (vector3.y + fh);
            } else if (vector3.x + fw <= vx && !ctx_solid_top(ctx, type)) {
                num5 = i;
                num6 = j;
                if (num6 != num8)
                    result.x = vx - (vector3.x + fw);
                if (num7 == num5)
                    result.y = vector.y;
            } else if (vector3.x >= vx + 16.0f && !ctx_solid_top(ctx, type)) {
                num5 = i;
                num6 = j;
                if (num6 != num8)
                    result.x = vx + 16.0f - vector3.x;
                if (num7 == num5)
                    result.y = vector.y;
            } else if (vector3.y >= vy + (float)num9 && !ctx_solid_top(ctx, type)) {
                num7 = i;
                num8 = j;
                result.y = vy + (float)num9 - vector3.y + 0.01f;
                if (num8 == num6)
                    result.x = vector.x + 0.01f;
            }
        }
    }
    return result;
}

/* Collision.SwitchTiles (the entity-less overload at Collision.cs 2236-2237
 * forwards here). */
int tr_collision_switch_tiles(tr_collision_ctx_t *ctx, tr_vec2_t pos,
                              int32_t width, int32_t height, tr_vec2_t old_pos,
                              int32_t obj_type)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int32_t j;
    float fw = (float)width;
    float fh = (float)height;

    num = f32_to_i32(pos.x / 16.0f) - 1;
    num2 = f32_to_i32((pos.x + fw) / 16.0f) + 2;
    num3 = f32_to_i32(pos.y / 16.0f) - 1;
    num4 = f32_to_i32((pos.y + fh) / 16.0f) + 2;
    if (num < 0)
        num = 0;
    if (num2 > ctx->max_tiles_x)
        num2 = ctx->max_tiles_x;
    if (num3 < 0)
        num3 = 0;
    if (num4 > ctx->max_tiles_y)
        num4 = ctx->max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int32_t type;
            int32_t plate;
            float vx;
            float vy;
            int flag;
            int32_t num5;
            int flag2;

            if (!tile_in(ctx, i, j))
                continue;
            type = (int32_t)tile_type(ctx, i, j);
            plate = tr_collision_tbl_pressure_plate(type);
            if (!tile_active(ctx, i, j)
                || ((plate == -1 || plate == -3) && type != 210 && type != 443))
                continue;
            vx = (float)(i * 16);
            vy = (float)(j * 16 + 12);
            flag = 0;
            if (plate == -4) {
                if (obj_type == 4) {
                    float r1x = 0.0f;
                    float r1y = 0.0f;
                    float r1w = 0.0f;
                    float r1h = 0.0f;
                    int32_t fx = (int32_t)tile_frame_x(ctx, i, j) / 22;

                    switch (fx) {
                    case 0:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16 + 16 - 10);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 1:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 16.0f;
                        r1h = 10.0f;
                        break;
                    case 2:
                        r1x = (float)(i * 16);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    case 3:
                        r1x = (float)(i * 16 + 16 - 10);
                        r1y = (float)(j * 16);
                        r1w = 10.0f;
                        r1h = 16.0f;
                        break;
                    default:
                        break;
                    }
                    if (float_intersect(r1x, r1y, r1w, r1h, pos.x, pos.y, fw, fh)
                        && !float_intersect(r1x, r1y, r1w, r1h, old_pos.x, old_pos.y, fw, fh))
                        return 1;
                }
                flag = 1;
            }
            if (flag || !(pos.x + fw > vx) || !(pos.x < vx + 16.0f) || !(pos.y + fh > vy)
                || !((double)pos.y < (double)vy + 4.01))
                continue;
            if (type == 210) {
                kill_tile_clear(ctx, i, j);
            } else {
                if (old_pos.x + fw > vx && old_pos.x < vx + 16.0f && old_pos.y + fh > vy
                    && (double)old_pos.y < (double)vy + 16.01)
                    continue;
                if (type == 443) {
                    continue;
                }
                num5 = (int32_t)tile_frame_y(ctx, i, j) / 18;
                if (plate >= 0)
                    num5 = plate;
                flag2 = 1;
                if ((num5 == 4 || num5 == 2 || num5 == 3 || num5 == 6 || num5 == 7)
                    && obj_type != 1)
                    flag2 = 0;
                if (num5 == 5 && (obj_type == 1 || obj_type == 4))
                    flag2 = 0;
                if (!flag2)
                    continue;
                if (num5 == 7)
                    kill_tile_clear(ctx, i, j);
                return 1;
            }
        }
    }
    return 0;
}
