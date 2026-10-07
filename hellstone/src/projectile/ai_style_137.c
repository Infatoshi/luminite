/* Exact port of Projectile.VanillaAI aiStyle 137 (Lightning Aura).
 * Oracle: Projectile.cs 28644-28646 dispatch, AI_137_LightningAura
 * 49591-49718, Colliding 12377-12386, AI_137_CanHit 50597-50619.
 * Census types 688, 689, 690. Unknown types fail closed.
 *
 * SoundEngine.PlayTrackedSound and Utils.PlotTileLine lighting are
 * skipped under Main.dedServ. Dust.NewDust screen-culls before RNG
 * (Dust.cs 161-165); writes after a culled call land on Main.dust[6000].
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style137_types[] = { 688, 689, 690 };

int tr_projectile_style137_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style137_types) / sizeof(k_style137_types[0]); i++) {
        if (k_style137_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(const tr_tick_projectile_t *proj)
{
    /* Entity.Center. Entity.cs 77. Integer half-width. */
    return proj->position.x + (float)(proj->width / 2);
}

static float center_y(const tr_tick_projectile_t *proj)
{
    return proj->position.y + (float)(proj->height / 2);
}

static void set_center(tr_tick_projectile_t *proj, float cx, float cy)
{
    /* Entity.Center setter. Entity.cs 79-80. */
    proj->position.x = cx - (float)(proj->width / 2);
    proj->position.y = cy - (float)(proj->height / 2);
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t def)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    float len;
    tr_tick_vec2_t o;
    if ((v.x == 0.0f && v.y == 0.0f) || v.x != v.x || v.y != v.y)
        return def;
    len = vec_len(v);
    if (len == 0.0f || len != len)
        return def;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    o.x = v.x * (1.0f / len);
    o.y = v.y * (1.0f / len);
    return o;
}

static tr_tick_vec2_t vec_rotated_by(tr_tick_vec2_t v, double radians)
{
    /* Utils.RotatedBy around origin. Utils.cs 966-974. */
    float c;
    float s;
    tr_tick_vec2_t r;
    c = (float)cos(radians);
    s = (float)sin(radians);
    r.x = v.x * c - v.y * s;
    r.y = v.x * s + v.y * c;
    return r;
}

static int32_t to_tile_coord(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035. */
    return tr_f32_to_i32(v) >> 4;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int float_intersect(float r1x, float r1y, float r1w, float r1h,
                           float r2x, float r2y, float r2w, float r2h)
{
    /* Utils.FloatIntersect. Utils.cs 847-852. */
    if (r1x > r2x + r2w || r1x + r1w < r2x || r1y > r2y + r2h)
        return 0;
    return r1y + r1h >= r2y;
}

static float rect_distance(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                           float px, float py)
{
    /* Utils.Distance(Rectangle, Vector2). Utils.cs 869-897. */
    float left = (float)rx;
    float top = (float)ry;
    float width = (float)rw;
    float height = (float)rh;
    float right = left + width;
    float bottom = top + height;
    tr_tick_vec2_t a;
    tr_tick_vec2_t b;

    if (float_intersect(left, top, width, height, px, py, 0.0f, 0.0f))
        return 0.0f;
    if (px >= left && px <= right) {
        if (py < top)
            return top - py;
        return py - bottom;
    }
    if (py >= top && py <= bottom) {
        if (px < left)
            return left - px;
        return px - right;
    }
    if (px < left) {
        a.x = px;
        a.y = py;
        if (py < top) {
            b.x = left;
            b.y = top;
        } else {
            b.x = left;
            b.y = bottom;
        }
        a.x -= b.x;
        a.y -= b.y;
        return vec_len(a);
    }
    a.x = px;
    a.y = py;
    if (py < top) {
        b.x = right;
        b.y = top;
    } else {
        b.x = right;
        b.y = bottom;
    }
    a.x -= b.x;
    a.y -= b.y;
    return vec_len(a);
}

static int dust_on_screen(const tr_tick_sim_t *sim, float x, float y)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before any NewDust RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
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

static int dummy_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_BOOL)
        return -1;
    f->b = v ? 1u : 0u;
    return 0;
}

static int dummy_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_F32)
        return -1;
    f->u.f32 = v;
    return 0;
}

static int dummy_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = x;
    f->u.vec2.y = y;
    return 0;
}

static int dummy_mul_add_vel(tr_ck_value_t *obj, float mul, float ax, float ay)
{
    tr_ck_value_t *f = ck_obj_field(obj, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return -1;
    f->u.vec2.x = f->u.vec2.x * mul + ax;
    f->u.vec2.y = f->u.vec2.y * mul + ay;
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

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int in_world_fluff(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t fluff)
{
    /* WorldGen.InWorld. WorldGen.cs 51880. */
    if (x >= fluff && x < sim->world.max_tiles_x - fluff && y >= fluff)
        return y < sim->world.max_tiles_y - fluff;
    return 0;
}

static int cond_is_solid(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Conditions.IsSolid. Conditions.cs 45-54. */
    const tr_world_t *w;
    int32_t type;
    if (!in_world_fluff(sim, x, y, 10))
        return 0;
    w = &sim->ck->world;
    if (!tile_active(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (type < 0 || type >= 699)
        return 0;
    return sim->world.tile_solid[type] != 0;
}

static int cond_not_null(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Conditions.NotNull. Conditions.cs 70. Tilemap in-range is never null. */
    (void)sim;
    return tile_in(&sim->ck->world, x, y);
}

static int search_check(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* GenSearch.Check requireAll. GenSearch.cs 19-26. */
    return cond_not_null(sim, x, y) && cond_is_solid(sim, x, y);
}

static int find_down(tr_tick_sim_t *sim, int32_t ox, int32_t oy, int32_t max_d,
                     int32_t *out_x, int32_t *out_y)
{
    /* Searches.Down. Searches.cs 56-64. */
    int32_t i;
    int32_t y;
    for (i = 0; i < max_d && oy + i < sim->world.max_tiles_y; i++) {
        y = oy + i;
        if (search_check(sim, ox, y)) {
            *out_x = ox;
            *out_y = y;
            return 1;
        }
    }
    return 0;
}

static int find_up(tr_tick_sim_t *sim, int32_t ox, int32_t oy, int32_t max_d,
                   int32_t *out_x, int32_t *out_y)
{
    /* Searches.Up. Searches.cs 76-82. */
    int32_t i;
    int32_t y;
    for (i = 0; i < max_d; i++) {
        y = oy - i;
        if (search_check(sim, ox, y)) {
            *out_x = ox;
            *out_y = y;
            return 1;
        }
    }
    return 0;
}

static int wg_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile noDoors=false. WorldGen.cs 51917-51933. Catch as 0. */
    const tr_world_t *w = &sim->ck->world;
    int32_t type;
    if (!tile_in(w, x, y))
        return 0;
    if (!tile_active(w, x, y) || tile_actuated(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    if (type < 0 || type >= 699)
        return 0;
    if (!sim->world.tile_solid[type] || sim->world.tile_solid_top[type])
        return 0;
    if (tile_half(w, x, y) || tile_slope(w, x, y) != 0)
        return 0;
    return 1;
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

static int can_hit_line(tr_tick_sim_t *sim, float x1, float y1, float x2, float y2)
{
    tr_collision_query_t cq;
    fill_cq(sim, &cq);
    return tr_collision_can_hit_line(&cq, x1, y1, 0, 0, x2, y2, 0, 0);
}

static int ai_137_can_hit(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                          float tx, float ty)
{
    /* Projectile.AI_137_CanHit. Projectile.cs 50597-50619. */
    tr_tick_vec2_t vector;
    tr_tick_vec2_t v;
    tr_tick_vec2_t spinning;
    tr_tick_vec2_t mid;
    tr_tick_vec2_t off;
    tr_tick_vec2_t unit_y;
    float len;
    int flag;

    if (wg_solid_tile(sim, to_tile_coord(tx), to_tile_coord(ty)))
        return 0;
    vector.x = center_x(proj);
    vector.y = proj->position.y + 20.0f;
    flag = can_hit_line(sim, vector.x, vector.y, tx, ty);
    if (!flag) {
        v.x = tx - vector.x;
        v.y = ty - vector.y;
        unit_y.x = 0.0f;
        unit_y.y = 1.0f;
        spinning = vec_safe_norm(v, unit_y);
        mid.x = vector.x + (tx - vector.x) * 0.5f;
        mid.y = vector.y + (ty - vector.y) * 0.5f;
        len = vec_len(v);
        off = vec_rotated_by(spinning, 1.5707963705062866);
        off.x = mid.x + off.x * len * 0.2f;
        off.y = mid.y + off.y * len * 0.2f;
        if (can_hit_line(sim, vector.x, vector.y, off.x, off.y)
            && can_hit_line(sim, off.x, off.y, tx, ty))
            flag = 1;
        if (!flag) {
            off = vec_rotated_by(spinning, -1.5707963705062866);
            off.x = mid.x + off.x * len * 0.2f;
            off.y = mid.y + off.y * len * 0.2f;
            if (can_hit_line(sim, vector.x, vector.y, off.x, off.y)
                && can_hit_line(sim, off.x, off.y, tx, ty))
                flag = 1;
        }
    }
    return flag;
}

static int style137_colliding(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                              int32_t nwx, int32_t nwy, int32_t nww, int32_t nwh)
{
    /* Projectile.Colliding aiStyle 137. Projectile.cs 12377-12386. */
    int32_t mx;
    int32_t my;
    float cx;
    float cy;
    float dist;
    float lim;
    float tcx;
    float tcy;

    mx = tr_f32_to_i32(proj->position.x);
    my = tr_f32_to_i32(proj->position.y);
    if (!rect_intersects(mx, my, proj->width, proj->height, nwx, nwy, nww, nwh))
        return 0;
    cx = center_x(proj);
    cy = center_y(proj);
    dist = rect_distance(nwx, nwy, nww, nwh, cx, cy);
    lim = (float)(proj->height / 2 - 20);
    if (!(dist < lim))
        return 0;
    tcx = (float)(nwx + nww / 2);
    tcy = (float)(nwy + nwh / 2);
    if (ai_137_can_hit(sim, proj, tcx, tcy))
        return 1;
    tcx = (float)nwx + (float)(nww / 2);
    tcy = (float)nwy;
    if (ai_137_can_hit(sim, proj, tcx, tcy))
        return 1;
    return 0;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. ignoreDontTakeDamage is false. */
    if (!npc->active || !npc->chaseable || npc->life_max <= 5)
        return 0;
    if (npc->dont_take_damage || npc->friendly || npc->immortal)
        return 0;
    return 1;
}

static int search_npcs(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 49613-49618. */
    int32_t i;
    int32_t nx;
    int32_t ny;
    float cx;
    float cy;
    float lim;
    const tr_tick_npc_t *npc;

    cx = center_x(proj);
    cy = center_y(proj);
    lim = (float)(proj->width / 2);
    for (i = 0; i < 200; i++) {
        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc_can_be_chased(npc))
            continue;
        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (!(rect_distance(nx, ny, npc->width, npc->height, cx, cy) < lim))
            continue;
        if (style137_colliding(sim, proj, nx, ny, npc->width, npc->height))
            return 1;
    }
    return 0;
}

static tr_tick_vec2_t next_vector2_unit(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextVector2Unit. Utils.cs 762. */
    float range;
    float ang;
    tr_tick_vec2_t v;
    range = (float)3.14159265358979323846 * 2.0f;
    ang = range * (float)tr_rng_next_double(&sim->main_rand, site);
    v.x = (float)cos((double)ang);
    v.y = (float)sin((double)ang);
    return v;
}

static int dust_loop_j(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       float vector2x, float vector2y, int32_t num4)
{
    /* Projectile.cs 49669-49686. */
    int j;
    int rc;
    tr_ck_value_t *slot;
    tr_tick_vec2_t vector3;
    tr_tick_vec2_t target;
    tr_tick_vec2_t vel;
    tr_tick_vec2_t zero;
    float scale;
    float cx;
    float cy;

    cx = center_x(proj);
    cy = center_y(proj);
    scale = (float)((proj->height - num4) / 2);
    zero.x = 0.0f;
    zero.y = 0.0f;
    for (j = 0; j < 4; j++) {
        if (tr_rng_next_max(&sim->main_rand, 6, 49670u) != 0)
            continue;
        vector3 = next_vector2_unit(sim, 49673u);
        if (fabsf(vector3.x) < 0.12f)
            continue;
        target.x = cx + vector3.x * scale;
        target.y = cy + vector3.y * scale;
        if (wg_solid_tile(sim, to_tile_coord(target.x), to_tile_coord(target.y)))
            continue;
        if (!ai_137_can_hit(sim, proj, target.x, target.y))
            continue;
        if (dust_on_screen(sim, target.x, target.y)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 49677");
        }
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        vel.x = vector2x - target.x;
        vel.y = vector2y - target.y;
        vel = vec_safe_norm(vel, zero);
        if (dummy_set_vec2(slot, "position", target.x, target.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].position Projectile.cs 49678");
        if (dummy_set_vec2(slot, "velocity", vel.x, vel.y) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 49679");
        if (dummy_set_f32(slot, "scale", 0.7f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 49680");
        if (dummy_set_f32(slot, "fadeIn", 1.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].fadeIn Projectile.cs 49681");
        if (dummy_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 49682");
        if (dummy_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 49683");
    }
    return TR_TICK_OK;
}

static int dust_loop_l(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                       float vector2x, float vector2y)
{
    /* Projectile.cs 49705-49714. */
    int l;
    int rc;
    tr_ck_value_t *slot;
    float dx;
    float dy;
    int32_t dh;

    dx = vector2x - 8.0f;
    dy = vector2y;
    dh = proj->height / 2 - 40;
    (void)dh;
    for (l = 0; l < 4; l++) {
        if (tr_rng_next_max(&sim->main_rand, 10, 49706u) != 0)
            continue;
        if (dust_on_screen(sim, dx, dy)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Dust.NewDust on-screen Projectile.cs 49707");
        }
        slot = NULL;
        rc = dust_dummy_slot(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (!slot)
            continue;
        if (dummy_mul_add_vel(slot, 0.6f, 0.0f, -2.0f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].velocity Projectile.cs 49708");
        if (dummy_set_f32(slot, "scale", 0.7f) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].scale Projectile.cs 49711");
        if (dummy_set_bool(slot, "noGravity", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noGravity Projectile.cs 49712");
        if (dummy_set_bool(slot, "noLight", 1) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "Main.dust[6000].noLight Projectile.cs 49713");
    }
    return TR_TICK_OK;
}

static int seat_aura(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     int32_t num, int32_t num2, int32_t num5)
{
    /* Projectile.cs 49625-49658. */
    int32_t ox;
    int32_t oy;
    int32_t rx;
    int32_t ry;
    int32_t r2x;
    int32_t r2y;
    int32_t num6;
    float center_wx;
    float center_wy;
    float vector_y;

    proj->local_ai[0] = 1.0f;
    proj->velocity.x = 0.0f;
    proj->velocity.y = 0.0f;
    ox = to_tile_coord(center_x(proj));
    oy = to_tile_coord(center_y(proj));
    if (!find_down(sim, ox, oy, 500, &rx, &ry)) {
        proj->position.y += 16.0f;
        return 1;
    }
    if (!find_up(sim, rx, ry - 1, num, &r2x, &r2y)) {
        r2x = ox;
        r2y = oy - num - 1;
    }
    num6 = 0;
    if (tile_in(&sim->ck->world, rx, ry) && tile_half(&sim->ck->world, rx, ry))
        num6 += 8;
    center_wx = (float)rx * 16.0f + 8.0f;
    center_wy = (float)ry * 16.0f + (float)num6;
    vector_y = (float)r2y * 16.0f;
    /* Entity.Size setter. Entity.cs 160-163. */
    proj->width = tr_f32_to_i32(1.0f);
    proj->height = tr_f32_to_i32(center_wy - vector_y);
    if (proj->height > num * 16)
        proj->height = num * 16;
    if (proj->height < num5 * 16)
        proj->height = num5 * 16;
    proj->height *= 2;
    proj->width = tr_f32_to_i32((float)proj->height * 1.0f);
    if (proj->width > num2)
        proj->width = num2;
    set_center(proj, center_wx, center_wy);
    (void)r2x;
    return 0;
}

int tr_projectile_ai_style_137(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t owner;
    int32_t frames;
    int early;
    int rc;
    float vector2x;
    float vector2y;
    const tr_tick_player_t *pl;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 137 has no sim");
    if (!tr_projectile_style137_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaAI aiStyle 137 type=%d Projectile.cs 49591",
                                (int)proj->type);
    }

    /* Projectile.cs 49593-49604. */
    num = 10;
    num2 = 999;
    num3 = 30;
    num4 = 40;
    num5 = 4;
    proj->knock_back = 0.0f;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Lightning Aura owner=%d Projectile.cs 49599",
                                (int)owner);
    }
    pl = &sim->players[owner];
    if (pl->set_monk_t2)
        num3 -= 5;
    if (pl->set_monk_t3) {
        num = 14;
        num5 = 8;
    }

    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= (float)num3)
        proj->ai[0] = 0.0f;

    if (proj->ai[0] == 0.0f) {
        /* PlayTrackedSound skipped under Main.dedServ. Projectile.cs 49622. */
        (void)search_npcs(sim, proj);
    }

    if (proj->local_ai[0] == 0.0f) {
        early = seat_aura(sim, proj, num, num2, num5);
        if (early)
            return TR_TICK_OK;
    }

    /* Projectile.cs 49660-49664. */
    proj->frame_counter++;
    if (proj->frame_counter >= 8) {
        proj->frame_counter = 0;
        proj->frame++;
        frames = 0;
        if (proj->type >= 0 && proj->type < 1022)
            frames = sim->world.proj_frames[proj->type];
        if (proj->frame >= frames)
            proj->frame = 0;
    }

    /* DelegateMethods.v3_1 and PlotTileLine CastLightOpen are lighting.
     * Projectile.cs 49666-49667. */

    vector2x = center_x(proj);
    vector2y = proj->position.y + (float)num4;
    rc = dust_loop_j(sim, proj, vector2x, vector2y, num4);
    if (rc != TR_TICK_OK)
        return rc;
    /* Projectile.cs 49688: for (k = 0; k < 0; k++) is a zero-trip loop. */
    rc = dust_loop_l(sim, proj, vector2x, vector2y);
    if (rc != TR_TICK_OK)
        return rc;

    proj->tile_collide = 1;
    proj->velocity.y += 0.2f;
    return TR_TICK_OK;
}
