/* Exact port of NPC.AI_114_Dragonflies.
 * Oracle: NPC.cs 32009-32012 / 35603-35751. Census ai_styles.json style=114. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style114_types[] = {
    595, 596, 597, 598, 599, 600, 601
};

int tr_npc_style114_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style114_types) / sizeof(k_style114_types[0]); i++) {
        if (k_style114_types[i] == type)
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

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. */
    float inv = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * inv;
    *out_y = y * inv;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_safe_normalize(float x, float y, float def_x, float def_y,
                                float *out_x, float *out_y)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1052. */
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *out_x = def_x;
        *out_y = def_y;
        return;
    }
    vec2_normalize(x, y, out_x, out_y);
}

static void next_vector2_unit(tr_tick_sim_t *sim, uint32_t site,
                              float *out_x, float *out_y)
{
    /* Utils.NextVector2Unit. Utils.cs 762. rotationRange = (float)Math.PI * 2f. */
    float angle = ((float)3.14159265358979323846 * 2.0f) * rng_next_float(sim, site);
    *out_x = (float)cos((double)angle);
    *out_y = (float)sin((double)angle);
}

static void next_vector2_circular(tr_tick_sim_t *sim, float half_w, float half_h,
                                  uint32_t site, float *out_x, float *out_y)
{
    /* Utils.NextVector2Circular. Utils.cs 763. */
    float ux;
    float uy;
    float scale;
    next_vector2_unit(sim, site, &ux, &uy);
    scale = rng_next_float(sim, site);
    *out_x = ux * half_w * scale;
    *out_y = uy * half_h * scale;
}

static void next_vector2_circular_edge(tr_tick_sim_t *sim, float half_w, float half_h,
                                       uint32_t site, float *out_x, float *out_y)
{
    /* Utils.NextVector2CircularEdge. Utils.cs 764. */
    float ux;
    float uy;
    next_vector2_unit(sim, site, &ux, &uy);
    *out_x = ux * half_w;
    *out_y = uy * half_h;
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

static float npc_distance_to(const tr_tick_npc_t *npc, float ox, float oy)
{
    /* Entity.Distance. Entity.cs 179. */
    return vec2_dist(npc_center_x(npc), npc_center_y(npc), ox, oy);
}

static void npc_direction_to(const tr_tick_npc_t *npc, float dest_x, float dest_y,
                             float *out_x, float *out_y)
{
    /* Entity.DirectionTo. Entity.cs 181. */
    vec2_normalize(dest_x - npc_center_x(npc), dest_y - npc_center_y(npc),
                   out_x, out_y);
}

static void npc_direction_from(const tr_tick_npc_t *npc, float src_x, float src_y,
                               float *out_x, float *out_y)
{
    /* Entity.DirectionFrom. Entity.cs 182. */
    vec2_normalize(npc_center_x(npc) - src_x, npc_center_y(npc) - src_y,
                   out_x, out_y);
}

static float rect_point_distance(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                                 float px, float py)
{
    /* Utils.Distance(Rectangle, Vector2). Utils.cs 869-898. */
    float left = (float)rx;
    float top = (float)ry;
    float right = (float)(rx + rw);
    float bottom = (float)(ry + rh);

    /* FloatIntersect(r, point, 0, 0). Utils.cs 577-581. */
    if (!(left > px || top > py || left + (float)rw < px || top + (float)rh < py))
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
        if (py < top)
            return vec2_dist(px, py, (float)rx, (float)ry);
        return vec2_dist(px, py, (float)rx, (float)(ry + rh));
    }
    if (py < top)
        return vec2_dist(px, py, (float)(rx + rw), (float)ry);
    return vec2_dist(px, py, (float)(rx + rw), (float)(ry + rh));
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

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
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

static int16_t tile_frame_x(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->state[tid(w, x, y)].frame_x;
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

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    int solid;
    int solid_top;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    solid = main_tile_solid(sim, type);
    if (solid < 0)
        return -1;
    if (!solid)
        return 0;
    solid_top = main_tile_solid_top(sim, type);
    if (solid_top < 0)
        return -1;
    if (solid_top)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int find_cattail_top(tr_tick_sim_t *sim, int32_t land_x, int32_t land_y,
                            int32_t *cattail_x, int32_t *cattail_y)
{
    /* NPC.FindCattailTop. NPC.cs 64650-64672. */
    const tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t j;

    *cattail_x = land_x;
    *cattail_y = land_y;
    if (!tr_worldgen_in_world(land_x, land_y, 31, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    num = 1;
    for (i = land_x - 30; i <= land_x + 30; i++) {
        for (j = land_y - 20; j <= land_y + 20; j++) {
            if (!tile_in(w, i, j))
                continue;
            if (tile_active(w, i, j) && tile_type_at(w, i, j) == 519
                && tile_frame_x(w, i, j) >= 180
                && tr_rng_next_max(&sim->main_rand, num, 64661u) == 0) {
                *cattail_x = i;
                *cattail_y = j;
                num++;
            }
        }
    }
    if (*cattail_x != land_x || *cattail_y != land_y)
        return 1;
    return 0;
}

static int random_home_velocity(tr_tick_sim_t *sim, tr_tick_npc_t *npc, uint32_t site)
{
    float cx;
    float cy;
    float ex;
    float ey;

    next_vector2_circular(sim, 5.0f, 3.0f, site, &cx, &cy);
    next_vector2_circular_edge(sim, 5.0f, 3.0f, site, &ex, &ey);
    npc->velocity.x = (cx + ex) * 0.4f;
    npc->velocity.y = (cy + ey) * 0.4f;
    return TR_TICK_OK;
}

static int case0_hover(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 35617-35632. */
    npc->velocity.x *= 0.94f;
    npc->velocity.y *= 0.94f;
    if (sim->world.net_mode != 1) {
        int32_t wait;
        npc->ai[1] += 1.0f;
        wait = 60 + tr_rng_next_max(&sim->main_rand, 60, 35619u);
        if (npc->ai[1] >= (float)wait) {
            float hx = npc->ai[2];
            float hy = npc->ai[3];
            float dist = npc_distance_to(npc, hx, hy);
            if (dist > 96.0f) {
                float dx;
                float dy;
                npc_direction_to(npc, hx, hy, &dx, &dy);
                npc->velocity.x = dx * 3.0f;
                npc->velocity.y = dy * 3.0f;
            } else if (dist > 16.0f) {
                float dx;
                float dy;
                float cx;
                float cy;
                npc_direction_to(npc, hx, hy, &dx, &dy);
                next_vector2_circular(sim, 1.0f, 0.5f, 35624u, &cx, &cy);
                npc->velocity.x = dx * 1.0f + cx;
                npc->velocity.y = dy * 1.0f + cy;
            } else {
                random_home_velocity(sim, npc, 35626u);
            }
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int case1_fly(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 35633-35672. */
    int32_t num = 4;
    int32_t num2;
    int32_t num3;
    int32_t i;
    const tr_world_t *w;

    if (npc_distance_to(npc, npc->ai[2], npc->ai[3]) > 112.0f)
        num = 200;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= (float)num) {
        npc->ai[1] = 0.0f;
        npc->ai[0] = 0.0f;
        npc->net_update = 1;
    }

    num2 = tr_f32_to_i32(npc_center_x(npc)) / 16;
    num3 = tr_f32_to_i32(npc_center_y(npc)) / 16;
    w = &sim->ck->world;
    for (i = num3; i < num3 + 3; i++) {
        int sol;
        if (!tile_in(w, num2, i))
            continue;
        sol = 0;
        if (tile_nactive(w, num2, i)) {
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, i));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 35649");
        }
        if (sol || tile_liquid(w, num2, i) > 0) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.9f;
            npc->velocity.y -= 0.2f;
        }
    }

    if (!(npc->velocity.y < 0.0f))
        return TR_TICK_OK;

    {
        int flag = 0;
        int32_t j;
        for (j = num3; j < num3 + 30; j++) {
            int sol;
            if (!tile_in(w, num2, j))
                continue;
            sol = 0;
            if (tile_nactive(w, num2, j)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num2, j));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 35663");
            }
            if (sol) {
                flag = 1;
                break;
            }
        }
        if (!flag && npc->velocity.y < 0.0f)
            npc->velocity.y *= 0.9f;
    }
    return TR_TICK_OK;
}

static int home_retarget(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 35721-35749. */
    float dx = npc->ai[2] - npc_center_x(npc);
    float dy = npc->ai[3] - npc_center_y(npc);
    int32_t max_value;
    int32_t tx;
    int32_t ty;
    int32_t cattail_x;
    int32_t cattail_y;
    int32_t num8;
    int32_t m;
    int solid;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (!(vec2_len(dx, dy) < 16.0f))
        return TR_TICK_OK;

    max_value = 30;
    tx = tr_f32_to_i32(npc->ai[2]) / 16;
    ty = tr_f32_to_i32(npc->ai[3]) / 16;
    if (tile_type_at(&sim->ck->world, tx, ty) != 519)
        max_value = 4;
    if (tr_rng_next_max(&sim->main_rand, max_value, 35729u) != 0)
        return TR_TICK_OK;

    if (find_cattail_top(sim, tx, ty, &cattail_x, &cattail_y)) {
        npc->ai[2] = (float)(cattail_x * 16);
        npc->ai[3] = (float)(cattail_y * 16);
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    num8 = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
    m = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    for (;;) {
        solid = worldgen_solid_tile(sim, num8, m);
        if (solid < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SolidTile OOB NPC.cs 35743");
        if (solid)
            break;
        if (!((double)m < sim->world.world_surface))
            break;
        m++;
    }
    m -= tr_rng_next_range(&sim->main_rand, 3, 6, 35746u);
    npc->ai[2] = (float)(num8 * 16);
    npc->ai[3] = (float)(m * 16);
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int flee_or_retarget(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num6 = 0.0f;
    float zero_x = 0.0f;
    float zero_y = 0.0f;
    int32_t k;
    int32_t l;
    int32_t n;
    int32_t pc;
    float cx;
    float cy;

    /* NPC.cs 35687-35720. */
    npc->local_ai[1] = 15.0f;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    for (k = 0; k < 200; k++) {
        tr_tick_npc_t *other;
        int32_t hx;
        int32_t hy;
        if (k >= n)
            continue;
        other = &sim->npcs[k];
        if (!other->active || other->damage <= 0 || other->friendly)
            continue;
        hx = tr_f32_to_i32(other->position.x);
        hy = tr_f32_to_i32(other->position.y);
        if (rect_point_distance(hx, hy, other->width, other->height, cx, cy) <= 100.0f) {
            float dx;
            float dy;
            num6 += 1.0f;
            npc_direction_from(npc, npc_center_x(other), npc_center_y(other), &dx, &dy);
            zero_x += dx;
            zero_y += dy;
        }
    }

    pc = sim->player_count;
    if (pc > TR_TICK_SIM_PLAYER_CAP)
        pc = TR_TICK_SIM_PLAYER_CAP;
    for (l = 0; l < 255; l++) {
        tr_tick_player_t *pl;
        int32_t hx;
        int32_t hy;
        if (l >= pc)
            continue;
        pl = &sim->players[l];
        if (!pl->active)
            continue;
        hx = tr_f32_to_i32(pl->position.x);
        hy = tr_f32_to_i32(pl->position.y);
        if (rect_point_distance(hx, hy, pl->width, pl->height, cx, cy) <= 150.0f) {
            float dx;
            float dy;
            num6 += 1.0f;
            npc_direction_from(npc, player_center_x(pl), player_center_y(pl), &dx, &dy);
            zero_x += dx;
            zero_y += dy;
        }
    }

    if (num6 > 0.0f) {
        float len;
        float nx;
        float ny;
        /* FNA Vector2 / float multiplies by 1 / divider. */
        {
            float inv_div = 1.0f / num6;
            zero_x *= inv_div;
            zero_y *= inv_div;
        }
        zero_x *= 2.0f;
        zero_y *= 2.0f;
        npc->velocity.x += zero_x;
        npc->velocity.y += zero_y;
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        if (len > 16.0f) {
            vec2_safe_normalize(npc->velocity.x, npc->velocity.y, 0.0f, 0.0f, &nx, &ny);
            npc->velocity.x = nx * 16.0f;
            npc->velocity.y = ny * 16.0f;
        }
        npc->ai[1] = -10.0f;
        npc->ai[0] = 1.0f;
        npc->ai[2] = cx + zero_x * 10.0f;
        npc->ai[3] = cy + zero_y * 10.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    return home_retarget(sim, npc);
}

int tr_npc_ai_style_114(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t mode;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_114 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_114 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style114_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=114 NPC.cs 35603",
                                (int)type);

    /* NPC.cs 35605-35614. */
    if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
        npc->local_ai[0] = 1.0f;
        npc->ai[2] = npc_center_x(npc);
        npc->ai[3] = npc_center_y(npc);
        rc = random_home_velocity(sim, npc, 35610u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[1] = 0.0f;
        npc->ai[0] = 1.0f;
        npc->net_update = 1;
    }

    mode = tr_f32_to_i32(npc->ai[0]);
    if (mode == 0) {
        rc = case0_hover(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (mode == 1) {
        rc = case1_fly(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->velocity.x != 0.0f)
        npc->direction = (npc->velocity.x > 0.0f) ? 1 : -1;

    if (npc->wet)
        npc->velocity.y = -3.0f;

    if (npc->local_ai[1] > 0.0f) {
        npc->local_ai[1] -= 1.0f;
        return TR_TICK_OK;
    }
    return flee_or_retarget(sim, npc);
}

int tr_npc_find_frame_style114(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int32_t num218 = 3;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame dragonfly types 595-601. NPC.cs 55253-55267. */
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
    if (!tr_npc_style114_supported_type(type) || type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-114 type NPC.cs 55253");
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    count = sim->world.npc_frame_count[type];
    if (npc->frame_counter >= (double)(count * num218))
        npc->frame_counter = 0.0;
    npc->frame.y = num * (tr_f64_to_i32(npc->frame_counter) / num218);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
