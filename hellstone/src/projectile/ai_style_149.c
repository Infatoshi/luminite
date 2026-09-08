/* Exact port of Projectile.VanillaAI aiStyle 149 (ProjAIStyleID.GolfBall).
 * Oracle: Projectile.cs 28680-28682 dispatch, AI_149_GolfBall 15160-15195,
 * GolfHelper.StepGolfBall / ContactListener (GolfHelper.cs 44-153, 261-265),
 * BallCollision.Step (BallCollision.cs 24-357). Census ai_styles.json
 * projectile style=149 types 721, 739-752.
 *
 * Supported types: 721 (Golf Ball) and the 14 dyed balls 739-752. Unknown
 * types fail closed. Dust.NewDustPerfect screen-culls before its own RNG;
 * later dummy writes still land on Main.dust[6000]. PlaySound and lighting
 * are skipped under Main.dedServ. Conveyor tiles 421/422 and golf hole 476
 * stay unimplemented until a fixture reaches them.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include "golf_materials.inc"

static const int32_t k_style149_types[] = {
    721, 739, 740, 741, 742, 743, 744, 745, 746, 747, 748, 749, 750, 751, 752
};

enum {
    TR_GOLF_BALL_RESTING = 0,
    TR_GOLF_BALL_MOVING = 1,
    TR_GOLF_BALL_OUT_OF_BOUNDS = 2
};

enum {
    TR_GOLF_PASS_NONE = 0,
    TR_GOLF_PASS_WATER = 1,
    TR_GOLF_PASS_HONEY = 2,
    TR_GOLF_PASS_LAVA = 3,
    TR_GOLF_PASS_TILE = 4
};

enum {
    TR_GOLF_EDGE_NONE = 0u,
    TR_GOLF_EDGE_TOP = 1u,
    TR_GOLF_EDGE_BOTTOM = 2u,
    TR_GOLF_EDGE_LEFT = 4u,
    TR_GOLF_EDGE_RIGHT = 8u,
    TR_GOLF_EDGE_TOP_LEFT_SLOPE = 0x10u,
    TR_GOLF_EDGE_TOP_RIGHT_SLOPE = 0x20u,
    TR_GOLF_EDGE_BOTTOM_LEFT_SLOPE = 0x40u,
    TR_GOLF_EDGE_BOTTOM_RIGHT_SLOPE = 0x80u
};

enum {
    TR_GOLF_TILE_HOLE = 476,
    TR_GOLF_TILE_CONVEYOR_LEFT = 421,
    TR_GOLF_TILE_CONVEYOR_RIGHT = 422,
    TR_GOLF_TILE_TEE = 494
};

typedef struct {
    int present;
    int nactive;
    uint16_t type;
    uint8_t slope;
    int half;
    int16_t frame_y;
    uint8_t liquid;
    uint8_t liquid_type;
} golf_tile_t;

typedef struct {
    tr_tick_vec2_t start;
    tr_tick_vec2_t end;
} golf_seg_t;

int tr_projectile_style149_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style149_types) / sizeof(k_style149_types[0]); i++) {
        if (k_style149_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static float vec_len_sq(tr_tick_vec2_t v)
{
    return v.x * v.x + v.y * v.y;
}

static float vec_dot(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    return a.x * b.x + a.y * b.y;
}

static tr_tick_vec2_t vec_sub(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x - b.x;
    o.y = a.y - b.y;
    return o;
}

static tr_tick_vec2_t vec_add(tr_tick_vec2_t a, tr_tick_vec2_t b)
{
    tr_tick_vec2_t o;
    o.x = a.x + b.x;
    o.y = a.y + b.y;
    return o;
}

static tr_tick_vec2_t vec_scale(tr_tick_vec2_t v, float s)
{
    tr_tick_vec2_t o;
    o.x = v.x * s;
    o.y = v.y * s;
    return o;
}

/* XNA Vector2.Normalize: 1f / (float)Math.Sqrt(x*x+y*y). Zero is Inf/NaN. */
static tr_tick_vec2_t vec_normalize(tr_tick_vec2_t v)
{
    float factor;
    tr_tick_vec2_t o;
    factor = 1.0f / vec_len(v);
    o.x = v.x * factor;
    o.y = v.y * factor;
    return o;
}

/* Vector2.Reflect. FNA Vector2.cs. */
static tr_tick_vec2_t vec_reflect(tr_tick_vec2_t v, tr_tick_vec2_t n)
{
    float num;
    tr_tick_vec2_t o;
    num = 2.0f * (v.x * n.x + v.y * n.y);
    o.x = v.x - num * n.x;
    o.y = v.y - num * n.y;
    return o;
}

static int32_t floor_div16(float v)
{
    /* (int)Math.Floor(v / 16f). BallCollision.cs 324-327. */
    return tr_f64_to_i32(floor((double)(v / 16.0f)));
}

static int32_t to_tile_coord(float v)
{
    /* Vector2.ToTileCoordinates. (int)(v / 16f). */
    return tr_f32_to_i32(v / 16.0f);
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static golf_tile_t golf_tile_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    golf_tile_t t;
    const tr_world_t *w;
    size_t id;
    uint32_t bits;

    memset(&t, 0, sizeof(t));
    if (!sim || !sim->ck)
        return t;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return t;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    t.present = 1;
    t.type = w->tile_type[id];
    t.nactive = ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
    t.half = (bits & TR_STATE_HALF_BLOCK) != 0;
    t.slope = (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    t.frame_y = w->state[id].frame_y;
    t.liquid = w->liquid[id].amount;
    t.liquid_type = (uint8_t)(w->liquid[id].flags & 3u);
    return t;
}

static int tbl_solid(const tr_tick_sim_t *sim, uint16_t type)
{
    if (type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int tbl_solid_top(const tr_tick_sim_t *sim, uint16_t type)
{
    if (type >= 699)
        return 0;
    return sim->world.tile_solid_top[type] != 0;
}

static int golf_mat_id(uint16_t type)
{
    if (type >= TR_GOLF_MAT_TILE_COUNT)
        return TR_GOLF_MAT_DEFAULT;
    return (int)k_golf_mat[type];
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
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
    int32_t rx, ry, rw, rh;
    int32_t vx, vy;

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

static int dust_dummy(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_section_t *sec;
    tr_ck_value_t *arr;
    int32_t i;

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
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || arr->n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing for dummy write Dust.cs 100");
    if (arr->u.seq.items[6000].kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    *out = &arr->u.seq.items[6000];
    return TR_TICK_OK;
}

static int dust_set_vec2(tr_ck_value_t *slot, const char *name, tr_tick_vec2_t v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = v.x;
    f->u.vec2.y = v.y;
    return 0;
}

static int dust_set_f32(tr_ck_value_t *slot, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(slot, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static tr_tick_vec2_t next_vec2_circular_edge(tr_tick_sim_t *sim, float hw, float hh,
                                              uint32_t site)
{
    /* Utils.NextVector2CircularEdge via NextVector2Unit. Utils.cs 762-765. */
    float two_pi;
    float ang;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * (float)tr_rng_next_double(&sim->main_rand, site);
    v.x = (float)cos((double)ang) * hw;
    v.y = (float)sin((double)ang) * hh;
    return v;
}

static int golf_bounce_dust(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            tr_tick_vec2_t normal, tr_tick_vec2_t velocity)
{
    tr_ck_value_t *slot = NULL;
    tr_tick_vec2_t center;
    tr_tick_vec2_t edge;
    tr_tick_vec2_t vel;
    int rc;

    /* GolfHelper.cs 77-82. NewDustPerfect then dummy writes + CircularEdge. */
    if (!(velocity.y < -0.3f && velocity.y > -2.0f && vec_len(velocity) > 1.0f))
        return TR_TICK_OK;
    center.x = proj->position.x + (float)(proj->width / 2);
    center.y = proj->position.y + (float)(proj->height / 2);
    if (dust_on_screen(sim, center)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Dust.NewDustPerfect on-screen GolfHelper.cs 78");
    }
    rc = dust_dummy(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (dust_set_vec2(slot, "position", center) != 0
        || dust_set_vec2(slot, "velocity", normal) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] pos/vel GolfHelper.cs 78");
    if (dust_set_f32(slot, "scale", 0.7f) != 0
        || dust_set_f32(slot, "fadeIn", 1.0f) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000] scale/fadeIn GolfHelper.cs 79");
    edge = next_vec2_circular_edge(sim, 0.5f, 0.4f, 81u);
    vel.x = normal.x * 0.5f + edge.x;
    vel.y = normal.y * 0.5f + edge.y;
    if (dust_set_vec2(slot, "velocity", vel) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity GolfHelper.cs 81");
    return TR_TICK_OK;
}

static int on_collision(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                        tr_tick_vec2_t *velocity, tr_tick_vec2_t normal,
                        const golf_tile_t *tile)
{
    int mat;
    float side;
    float direct;
    float vn;
    tr_tick_vec2_t vector;
    tr_tick_vec2_t vector2;

    /* GolfHelper.ContactListener.OnCollision. GolfHelper.cs 44-83. */
    mat = golf_mat_id(tile->type);
    side = k_golf_side[mat];
    direct = k_golf_direct[mat];
    vector = vec_scale(*velocity, side);
    vn = vec_dot(*velocity, normal);
    vector2 = vec_scale(normal, vn * (direct - side));
    *velocity = vec_add(vector, vector2);

    if (tile->type == TR_GOLF_TILE_CONVEYOR_LEFT
        || tile->type == TR_GOLF_TILE_CONVEYOR_RIGHT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented golf conveyor tile=%d GolfHelper.cs 50",
                                (int)tile->type);
    }
    if (tile->type == TR_GOLF_TILE_HOLE) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented golf hole GolfHelper.cs 65");
    }
    return golf_bounce_dust(sim, proj, normal, *velocity);
}

static void on_pass_through(tr_tick_vec2_t *velocity, float *angular, int type,
                            const golf_tile_t *tile)
{
    int mat;
    float damp;

    /* GolfHelper.ContactListener.OnPassThrough. GolfHelper.cs 133-153. */
    switch (type) {
    case TR_GOLF_PASS_WATER:
        *velocity = vec_scale(*velocity, 0.91f);
        *angular *= 0.91f;
        break;
    case TR_GOLF_PASS_HONEY:
        *velocity = vec_scale(*velocity, 0.8f);
        *angular *= 0.8f;
        break;
    case TR_GOLF_PASS_TILE:
        mat = golf_mat_id(tile->type);
        damp = k_golf_pass[mat];
        *velocity = vec_scale(*velocity, damp);
        *angular *= damp;
        break;
    case TR_GOLF_PASS_LAVA:
        break;
    default:
        break;
    }
}

static int is_position_inside_tile(tr_tick_vec2_t position, int32_t tx, int32_t ty,
                                   const golf_tile_t *tile)
{
    tr_tick_vec2_t vector;

    /* BallCollision.IsPositionInsideTile. BallCollision.cs 119-139. */
    if (tile->slope == 0 && !tile->half)
        return 1;
    vector.x = position.x / 16.0f - (float)tx;
    vector.y = position.y / 16.0f - (float)ty;
    switch (tile->slope) {
    case 0:
        return vector.y > 0.5f;
    case 1:
        return vector.y > vector.x;
    case 2:
        return vector.y > 1.0f - vector.x;
    case 3:
        return vector.y < 1.0f - vector.x;
    case 4:
        return vector.y < vector.x;
    default:
        return 0;
    }
}

static int check_pass_through(tr_tick_sim_t *sim, tr_tick_vec2_t center, int *type,
                              golf_tile_t *contact)
{
    int32_t tx;
    int32_t ty;
    golf_tile_t tile;
    float num;

    /* BallCollision.CheckForPassThrough. BallCollision.cs 86-116. */
    tx = to_tile_coord(center.x);
    ty = to_tile_coord(center.y);
    tile = golf_tile_at(sim, tx, ty);
    *contact = tile;
    *type = TR_GOLF_PASS_NONE;
    if (!tile.present)
        return 0;
    if (tile.nactive) {
        *type = TR_GOLF_PASS_TILE;
        return is_position_inside_tile(center, tx, ty, &tile);
    }
    if (tile.liquid > 0) {
        num = (float)(ty + 1) * 16.0f
            - (float)(int)tile.liquid / 255.0f * 16.0f;
        switch (tile.liquid_type) {
        case 1:
            *type = TR_GOLF_PASS_LAVA;
            break;
        case 2:
            *type = TR_GOLF_PASS_HONEY;
            break;
        default:
            *type = TR_GOLF_PASS_WATER;
            break;
        }
        return num < center.y;
    }
    return 0;
}

static int is_ball_in_world(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                            tr_tick_vec2_t size)
{
    float maxx;
    float maxy;

    /* BallCollision.IsBallInWorld. BallCollision.cs 141-147. */
    maxx = (float)sim->world.max_tiles_x * 16.0f - 32.0f;
    maxy = (float)sim->world.max_tiles_y * 16.0f - 32.0f;
    if (pos.x > 32.0f && pos.y > 32.0f && pos.x + size.x < maxx)
        return pos.y + size.y < maxy;
    return 0;
}

static int neighbor_solid(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    golf_tile_t tile;

    /* BallCollision.IsNeighborSolid. BallCollision.cs 331-337. */
    tile = golf_tile_at(sim, x, y);
    if (tile.present && tile.nactive && tbl_solid(sim, tile.type))
        return !tbl_solid_top(sim, tile.type);
    return 0;
}

static tr_tick_vec2_t closest_on_seg(tr_tick_vec2_t point, golf_seg_t seg)
{
    tr_tick_vec2_t value;
    tr_tick_vec2_t vector;
    float num;
    float num2;

    /* BallCollision.ClosestPointOnLineSegment. BallCollision.cs 339-352. */
    value = vec_sub(point, seg.start);
    vector = vec_sub(seg.end, seg.start);
    num = vec_len_sq(vector);
    num2 = vec_dot(value, vector) / num;
    if (num2 < 0.0f)
        return seg.start;
    if (num2 > 1.0f)
        return seg.end;
    return vec_add(seg.start, vec_scale(vector, num2));
}

static int get_slope_edge(uint32_t *edges, const golf_tile_t *tile,
                          tr_tick_vec2_t tile_pos, golf_seg_t *edge)
{
    /* BallCollision.GetSlopeEdge. BallCollision.cs 223-259. */
    switch (tile->slope) {
    case 0:
        return 0;
    case 1:
        *edges &= TR_GOLF_EDGE_BOTTOM | TR_GOLF_EDGE_LEFT
            | TR_GOLF_EDGE_BOTTOM_LEFT_SLOPE;
        if ((*edges & TR_GOLF_EDGE_BOTTOM_LEFT_SLOPE) == 0)
            return 0;
        edge->start = tile_pos;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y + 16.0f;
        return 1;
    case 2:
        *edges &= TR_GOLF_EDGE_BOTTOM | TR_GOLF_EDGE_RIGHT
            | TR_GOLF_EDGE_BOTTOM_RIGHT_SLOPE;
        if ((*edges & TR_GOLF_EDGE_BOTTOM_RIGHT_SLOPE) == 0)
            return 0;
        edge->start.x = tile_pos.x;
        edge->start.y = tile_pos.y + 16.0f;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y;
        return 1;
    case 3:
        *edges &= TR_GOLF_EDGE_TOP | TR_GOLF_EDGE_LEFT
            | TR_GOLF_EDGE_TOP_LEFT_SLOPE;
        if ((*edges & TR_GOLF_EDGE_TOP_LEFT_SLOPE) == 0)
            return 0;
        edge->start.x = tile_pos.x;
        edge->start.y = tile_pos.y + 16.0f;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y;
        return 1;
    case 4:
        *edges &= TR_GOLF_EDGE_TOP | TR_GOLF_EDGE_RIGHT
            | TR_GOLF_EDGE_TOP_RIGHT_SLOPE;
        if ((*edges & TR_GOLF_EDGE_TOP_RIGHT_SLOPE) == 0)
            return 0;
        edge->start = tile_pos;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y + 16.0f;
        return 1;
    default:
        return 0;
    }
}

static int get_top_or_bottom(tr_tick_sim_t *sim, uint32_t edges, int32_t x,
                             int32_t y, tr_tick_vec2_t tile_pos, golf_seg_t *edge)
{
    golf_tile_t self;
    golf_tile_t nb;

    /* BallCollision.GetTopOrBottomEdge. BallCollision.cs 261-287. */
    if ((edges & TR_GOLF_EDGE_BOTTOM) != 0) {
        nb = golf_tile_at(sim, x, y + 1);
        if (neighbor_solid(sim, x, y + 1) && nb.slope != 1 && nb.slope != 2
            && !nb.half)
            return 0;
        edge->start.x = tile_pos.x;
        edge->start.y = tile_pos.y + 16.0f;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y + 16.0f;
        return 1;
    }
    if ((edges & TR_GOLF_EDGE_TOP) != 0) {
        self = golf_tile_at(sim, x, y);
        nb = golf_tile_at(sim, x, y - 1);
        if (!self.half && neighbor_solid(sim, x, y - 1) && nb.slope != 3
            && nb.slope != 4)
            return 0;
        if (self.half)
            tile_pos.y += 8.0f;
        edge->start.x = tile_pos.x;
        edge->start.y = tile_pos.y;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y;
        return 1;
    }
    return 0;
}

static int get_left_or_right(tr_tick_sim_t *sim, uint32_t edges, int32_t x,
                             int32_t y, tr_tick_vec2_t tile_pos, golf_seg_t *edge)
{
    golf_tile_t tile;
    golf_tile_t nb;

    /* BallCollision.GetLeftOrRightEdge. BallCollision.cs 289-320. */
    if ((edges & TR_GOLF_EDGE_LEFT) != 0) {
        tile = golf_tile_at(sim, x, y);
        nb = golf_tile_at(sim, x - 1, y);
        if (neighbor_solid(sim, x - 1, y) && nb.slope != 1 && nb.slope != 3
            && (!nb.half || tile.half))
            return 0;
        edge->start.x = tile_pos.x;
        edge->start.y = tile_pos.y;
        edge->end.x = tile_pos.x;
        edge->end.y = tile_pos.y + 16.0f;
        if (tile.half)
            edge->start.y += 8.0f;
        return 1;
    }
    if ((edges & TR_GOLF_EDGE_RIGHT) != 0) {
        tile = golf_tile_at(sim, x, y);
        nb = golf_tile_at(sim, x + 1, y);
        if (neighbor_solid(sim, x + 1, y) && nb.slope != 2 && nb.slope != 4
            && (!nb.half || tile.half))
            return 0;
        edge->start.x = tile_pos.x + 16.0f;
        edge->start.y = tile_pos.y;
        edge->end.x = tile_pos.x + 16.0f;
        edge->end.y = tile_pos.y + 16.0f;
        if (tile.half)
            edge->start.y += 8.0f;
        return 1;
    }
    return 0;
}

static int collision_point_for_tile(tr_tick_sim_t *sim, uint32_t edges, int32_t x,
                                    int32_t y, tr_tick_vec2_t center,
                                    tr_tick_vec2_t *closest, float *dist_sq)
{
    golf_tile_t tile;
    tr_tick_vec2_t tile_pos;
    golf_seg_t edge;
    int flag;
    tr_tick_vec2_t pt;
    float d;

    /* BallCollision.GetCollisionPointForTile. BallCollision.cs 177-221. */
    tile = golf_tile_at(sim, x, y);
    if (!tile.present || !tile.nactive
        || (!tbl_solid(sim, tile.type) && !tbl_solid_top(sim, tile.type)))
        return 0;
    if (!tbl_solid(sim, tile.type) && tbl_solid_top(sim, tile.type)
        && tile.frame_y != 0)
        return 0;
    if (tbl_solid_top(sim, tile.type))
        edges &= TR_GOLF_EDGE_TOP | TR_GOLF_EDGE_BOTTOM_LEFT_SLOPE
            | TR_GOLF_EDGE_BOTTOM_RIGHT_SLOPE;
    tile_pos.x = (float)x * 16.0f;
    tile_pos.y = (float)y * 16.0f;
    flag = 0;
    memset(&edge, 0, sizeof(edge));
    if (get_slope_edge(&edges, &tile, tile_pos, &edge)) {
        *closest = closest_on_seg(center, edge);
        *dist_sq = vec_len_sq(vec_sub(*closest, center));
        flag = 1;
    }
    if (get_top_or_bottom(sim, edges, x, y, tile_pos, &edge)) {
        pt = closest_on_seg(center, edge);
        d = vec_len_sq(vec_sub(pt, center));
        if (!flag || d < *dist_sq) {
            *dist_sq = d;
            *closest = pt;
        }
        flag = 1;
    }
    if (get_left_or_right(sim, edges, x, y, tile_pos, &edge)) {
        pt = closest_on_seg(center, edge);
        d = vec_len_sq(vec_sub(pt, center));
        if (!flag || d < *dist_sq) {
            *dist_sq = d;
            *closest = pt;
        }
        flag = 1;
    }
    return flag;
}

static int closest_edge(tr_tick_sim_t *sim, tr_tick_vec2_t position,
                        tr_tick_vec2_t size, tr_tick_vec2_t velocity,
                        tr_tick_vec2_t *collision_point, golf_tile_t *collision_tile)
{
    int32_t left, top, width, height;
    int32_t right, bottom;
    uint32_t edges;
    tr_tick_vec2_t center;
    float best;
    tr_tick_vec2_t closest;
    float dist_sq;
    int32_t i, j;

    /* BallCollision.GetClosestEdgeToCircle. BallCollision.cs 149-175. */
    left = floor_div16(position.x);
    top = floor_div16(position.y);
    right = floor_div16(position.x + size.x);
    bottom = floor_div16(position.y + size.y);
    width = right - left + 1;
    height = bottom - top + 1;
    center.x = position.x + size.x * 0.5f;
    center.y = position.y + size.y * 0.5f;
    edges = TR_GOLF_EDGE_NONE;
    edges |= (velocity.y < 0.0f) ? TR_GOLF_EDGE_BOTTOM : TR_GOLF_EDGE_TOP;
    edges |= (velocity.x < 0.0f) ? TR_GOLF_EDGE_RIGHT : TR_GOLF_EDGE_LEFT;
    edges |= (velocity.y > velocity.x) ? TR_GOLF_EDGE_BOTTOM_LEFT_SLOPE
                                       : TR_GOLF_EDGE_TOP_RIGHT_SLOPE;
    edges |= (velocity.y > 0.0f - velocity.x) ? TR_GOLF_EDGE_BOTTOM_RIGHT_SLOPE
                                              : TR_GOLF_EDGE_TOP_LEFT_SLOPE;
    collision_point->x = 0.0f;
    collision_point->y = 0.0f;
    memset(collision_tile, 0, sizeof(*collision_tile));
    best = FLT_MAX;
    closest.x = 0.0f;
    closest.y = 0.0f;
    dist_sq = 0.0f;
    for (i = left; i < left + width; i++) {
        for (j = top; j < top + height; j++) {
            tr_tick_vec2_t delta;
            if (!collision_point_for_tile(sim, edges, i, j, center, &closest,
                                          &dist_sq))
                continue;
            if (dist_sq >= best)
                continue;
            delta = vec_sub(center, closest);
            if (vec_dot(velocity, delta) > 0.0f)
                continue;
            best = dist_sq;
            *collision_point = closest;
            *collision_tile = golf_tile_at(sim, i, j);
        }
    }
    {
        float r = size.x / 2.0f;
        return best < r * r;
    }
}

static int golf_step(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     float *angular, int *out_state)
{
    tr_tick_vec2_t position;
    tr_tick_vec2_t velocity;
    tr_tick_vec2_t size;
    float num;
    float num2;
    float num3;
    int32_t num4;
    float num5;
    float num6;
    int flag;
    int32_t i;
    int rc;

    /* BallCollision.Step. BallCollision.cs 24-84.
     * GolfHelper.PhysicsProperties = (0.3, 0.99). GolfHelper.cs 261. */
    position = proj->position;
    velocity = proj->velocity;
    size.x = (float)proj->width;
    size.y = (float)proj->height;
    num = *angular;
    num2 = size.x * 0.5f;
    num *= 0.99f;
    velocity = vec_scale(velocity, 0.99f);
    num3 = vec_len(velocity);
    if (num3 > 1000.0f) {
        velocity = vec_scale(vec_normalize(velocity), 1000.0f);
        num3 = 1000.0f;
    }
    num4 = tr_f64_to_i32(ceil((double)(num3 / 2.0f)));
    if (num4 < 1)
        num4 = 1;
    num5 = 1.0f / (float)num4;
    velocity = vec_scale(velocity, num5);
    num *= num5;
    num6 = 0.3f / (float)(num4 * num4);
    flag = 0;
    for (i = 0; i < num4; i++) {
        int pass_type;
        golf_tile_t contact;
        tr_tick_vec2_t collision_point;
        tr_tick_vec2_t center;

        velocity.y += num6;
        center.x = position.x + size.x * 0.5f;
        center.y = position.y + size.y * 0.5f;
        if (check_pass_through(sim, center, &pass_type, &contact)) {
            if (pass_type == TR_GOLF_PASS_TILE && tbl_solid(sim, contact.type)
                && !tbl_solid_top(sim, contact.type)) {
                velocity.x = 0.0f;
                velocity.y = 0.0f;
                num *= 0.0f;
                flag = 1;
            } else {
                on_pass_through(&velocity, &num, pass_type, &contact);
            }
        }
        position = vec_add(position, velocity);
        if (!is_ball_in_world(sim, position, size)) {
            *out_state = TR_GOLF_BALL_OUT_OF_BOUNDS;
            return TR_TICK_OK;
        }
        if (closest_edge(sim, position, size, velocity, &collision_point,
                         &contact)) {
            tr_tick_vec2_t vector;
            tr_tick_vec2_t half;

            center.x = position.x + size.x * 0.5f;
            center.y = position.y + size.y * 0.5f;
            vector = vec_normalize(vec_sub(center, collision_point));
            half = vec_scale(size, 0.5f);
            position = vec_sub(vec_add(collision_point,
                                       vec_scale(vector, num2 + 0.0001f)),
                               half);
            flag = 1;
            velocity = vec_reflect(velocity, vector);
            rc = on_collision(sim, proj, &velocity, vector, &contact);
            if (rc != TR_TICK_OK)
                return rc;
            num = (vector.x * velocity.y - vector.y * velocity.x) / num2;
        }
    }
    velocity = vec_scale(velocity, 1.0f / num5);
    num /= num5;
    *out_state = TR_GOLF_BALL_MOVING;
    if (flag && velocity.x > -0.01f && velocity.x < 0.01f && velocity.y <= 0.0f
        && velocity.y > 0.0f - 0.3f)
        *out_state = TR_GOLF_BALL_RESTING;
    proj->position = position;
    proj->velocity = velocity;
    *angular = num;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_149(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int state;
    int rc;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t oldp;
    int hit;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 149 has no sim");
    if (!tr_projectile_style149_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 149 type=%d Projectile.cs 28681",
                                (int)proj->type);
    }

    /* Projectile.AI_149_GolfBall. Projectile.cs 15160-15195. */
    if (!proj->npc_proj && proj->time_left < 10)
        proj->time_left = 10;

    if (proj->ai[1] == -1.0f) {
        int32_t tx;
        int32_t ty;
        golf_tile_t tile;
        float bx;
        float by;

        /* Framing.GetTileSafely(Bottom.ToTileCoordinates). Framing.cs 411. */
        bx = proj->position.x + (float)(proj->width / 2);
        by = proj->position.y + (float)proj->height;
        tx = to_tile_coord(bx);
        ty = to_tile_coord(by);
        tile = golf_tile_at(sim, tx, ty);
        if (!tile.present || !tile.nactive || tile.type != TR_GOLF_TILE_TEE) {
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
        return TR_TICK_OK;
    }

    rc = golf_step(sim, proj, &proj->local_ai[0], &state);
    if (rc != TR_TICK_OK)
        return rc;

    if (state == TR_GOLF_BALL_RESTING) {
        proj->damage = 0;
        /* netMode == 1 netUpdate is skipped. Projectile.cs 15177. */
    }
    proj->local_ai[1] = (float)state;
    proj->rotation += proj->local_ai[0];
    if (proj->velocity.y != 0.0f && state == TR_GOLF_BALL_MOVING)
        proj->rotation += proj->velocity.x * 0.1f + proj->velocity.y * 0.1f;

    if (state == TR_GOLF_BALL_MOVING && proj->owner == sim->world.my_player) {
        int plate_null;
        int plate_val;

        /* ForcePlateDetection[135] is null, so SwitchTiles always runs. */
        plate_null = tr_proj_sets_force_plate_detection_is_null(135);
        plate_val = tr_proj_sets_force_plate_detection(135);
        if ((plate_null || plate_val) && proj->local_ai[1] != 0.0f) {
            fill_ctx(sim, &ctx);
            pos.x = proj->position.x;
            pos.y = proj->position.y;
            oldp.x = proj->old_position.x;
            oldp.y = proj->old_position.y;
            hit = tr_collision_switch_tiles(&ctx, pos, proj->width, proj->height,
                                            oldp, 4);
            if (hit) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Collision.SwitchTiles Projectile.cs 15190");
            }
        }
    }
    /* netMode == 2 RemoteClient.CheckSection skipped. Projectile.cs 15193. */
    return TR_TICK_OK;
}
