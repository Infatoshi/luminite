/* Exact port of the inline aiStyle 64 firefly body.
 * Oracle: NPC.cs 24551-24738. Census ai_styles.json style=64 Firefly.
 * FindFrame: NPC.cs 55228-55252 (types 355, 358, 654, 677). */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style64_types[] = {
    355, 358, 654, 677
};

int tr_npc_style64_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style64_types) / sizeof(k_style64_types[0]); i++) {
        if (k_style64_types[i] == type)
            return 1;
    }
    return 0;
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

static int type_677_bounds_and_flee(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                    float *num1008, float *num1009)
{
    /* NPC.cs 24595-24665. */
    int flag50 = 1;
    int32_t point_x;
    int32_t point_y;
    int32_t num1019 = 40;
    int32_t n;
    int32_t pc;
    int32_t k;
    int32_t l;
    float cx;
    float cy;

    point_x = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
    point_y = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    if (point_x < num1019) {
        *num1008 += 0.5f;
        if (*num1008 > 3.0f)
            *num1008 = 3.0f;
        flag50 = 0;
    } else if (point_x > sim->world.max_tiles_x - num1019) {
        *num1008 -= 0.5f;
        if (*num1008 < -3.0f)
            *num1008 = -3.0f;
        flag50 = 0;
    }

    if (point_y < num1019) {
        *num1009 += 0.5f;
        if (*num1009 > 3.0f)
            npc->velocity.y = 3.0f;
        flag50 = 0;
    } else if (point_y > sim->world.max_tiles_y - num1019) {
        *num1009 -= 0.5f;
        if (*num1009 < -3.0f)
            *num1009 = -3.0f;
        flag50 = 0;
    }

    if (npc->local_ai[1] > 0.0f) {
        npc->local_ai[1] -= 1.0f;
        return TR_TICK_OK;
    }
    if (!flag50)
        return TR_TICK_OK;

    npc->local_ai[1] = 15.0f;
    {
        float num1020 = 0.0f;
        float zero_x = 0.0f;
        float zero_y = 0.0f;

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
                num1020 += 1.0f;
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
                num1020 += 1.0f;
                npc_direction_from(npc, player_center_x(pl), player_center_y(pl), &dx, &dy);
                zero_x += dx;
                zero_y += dy;
            }
        }

        if (num1020 > 0.0f) {
            float len;
            float nx;
            float ny;
            float num1023 = 2.0f;
            /* FNA Vector2 / float multiplies by 1 / divider. */
            {
                float inv_div = 1.0f / num1020;
                zero_x *= inv_div;
                zero_y *= inv_div;
            }
            zero_x *= num1023;
            zero_y *= num1023;
            npc->velocity.x += zero_x;
            npc->velocity.y += zero_y;
            len = vec2_len(npc->velocity.x, npc->velocity.y);
            if (len > 8.0f) {
                vec2_safe_normalize(npc->velocity.x, npc->velocity.y, 0.0f, 0.0f, &nx, &ny);
                npc->velocity.x = nx * 8.0f;
                npc->velocity.y = ny * 8.0f;
            }
            npc->local_ai[0] = 10.0f;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

static int glow_timer(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 24666-24687. */
    if (npc->local_ai[2] > 0.0f) {
        if (npc->local_ai[2] > 3.0f) {
            /* NPC.cs 24667-24676. */
            int32_t i3 = (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16;
            int32_t j3 = (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16;
            float s = npc->scale;
            int lrc;
            if (npc->type == 358)
                lrc = tr_light_add(sim, i3, j3, 0.10124999f * s, 0.21374999f * s, 0.225f * s);
            else if (npc->type == 654)
                lrc = tr_light_add(sim, i3, j3, 0.225f * s, 0.105000004f * s, 0.060000002f * s);
            else
                lrc = tr_light_add(sim, i3, j3, 0.109500006f * s, 0.15f * s, 0.0615f * s);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
        npc->local_ai[2] -= 1.0f;
        return TR_TICK_OK;
    }
    if (npc->local_ai[1] > 0.0f) {
        npc->local_ai[1] -= 1.0f;
        return TR_TICK_OK;
    }
    npc->local_ai[1] = (float)tr_rng_next_range(&sim->main_rand, 30, 180, 24684u);
    if (!sim->world.day_time
        || (double)(npc->position.y / 16.0f) > sim->world.world_surface + 10.0) {
        npc->local_ai[2] = (float)tr_rng_next_range(&sim->main_rand, 10, 30, 24686u);
    }
    return TR_TICK_OK;
}

static int avoid_water_and_tiles(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 float *num1009)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t num1026;
    int32_t num1027;
    int32_t num1028;
    int32_t num1030;
    int32_t num1031;
    int32_t num1032;
    int flag51;
    int sol;

    /* NPC.cs 24692-24720. */
    if (npc->velocity.y > 0.0f) {
        num1026 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        num1027 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        for (num1028 = num1027; num1028 < num1027 + 4; num1028++) {
            if (!tr_worldgen_in_world(num1026, num1028, 2, sim->world.max_tiles_x,
                                      sim->world.max_tiles_y))
                continue;
            if (!tile_in(w, num1026, num1028))
                continue;
            sol = 0;
            if (tile_nactive(w, num1026, num1028)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num1026, num1028));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 24697");
            }
            if (sol || tile_liquid(w, num1026, num1028) > 0) {
                *num1009 *= -1.0f;
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.9f;
            }
        }
    }

    if (npc->velocity.y < 0.0f) {
        flag51 = 0;
        num1030 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        num1031 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        for (num1032 = num1031; num1032 < num1031 + 30; num1032++) {
            if (!tr_worldgen_in_world(num1030, num1032, 2, sim->world.max_tiles_x,
                                      sim->world.max_tiles_y))
                continue;
            if (!tile_in(w, num1030, num1032))
                continue;
            if (!tile_nactive(w, num1030, num1032))
                continue;
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num1030, num1032));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 24711");
            if (sol)
                flag51 = 1;
        }
        if (!flag51) {
            *num1009 *= -1.0f;
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_064(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num1008;
    float num1009;
    int rc;
    int32_t type;
    int32_t num1024;
    tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_064 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_064 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style64_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=64 NPC.cs 24552",
                                (int)type);

    num1008 = npc->ai[0];
    num1009 = npc->ai[1];
    if (sim->world.net_mode != 1) {
        npc->local_ai[0] -= 1.0f;
        if (npc->ai[3] == 0.0f)
            npc->ai[3] = (float)tr_rng_next_range(&sim->main_rand, 75, 111, 24558u) * 0.01f;

        if (npc->local_ai[0] <= 0.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand, 60, 180, 24562u);
            ti = npc->target;
            if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
                ti = 0;
            pl = &sim->players[ti];
            {
                float num1010 = fabsf(npc_center_x(npc) - player_center_x(pl));
                if (num1010 > 700.0f && npc->local_ai[3] == 0.0f) {
                    float num1011 = (float)tr_rng_next_range(&sim->main_rand, 50, 151, 24565u) * 0.01f;
                    int32_t num1012;
                    int32_t num1013;
                    float num1014;
                    if (num1010 > 1000.0f)
                        num1011 = (float)tr_rng_next_range(&sim->main_rand, 150, 201, 24567u) * 0.01f;
                    else if (num1010 > 850.0f)
                        num1011 = (float)tr_rng_next_range(&sim->main_rand, 100, 151, 24569u) * 0.01f;
                    num1012 = npc->direction * tr_rng_next_range(&sim->main_rand, 100, 251, 24571u);
                    num1013 = tr_rng_next_range(&sim->main_rand, -50, 51, 24572u);
                    if (npc->position.y > pl->position.y - 100.0f)
                        num1013 -= tr_rng_next_range(&sim->main_rand, 100, 251, 24574u);
                    num1014 = num1011 / (float)sqrt((double)(num1012 * num1012 + num1013 * num1013));
                    num1008 = (float)num1012 * num1014;
                    num1009 = (float)num1013 * num1014;
                } else {
                    float num1015;
                    int32_t num1016;
                    int32_t num1017;
                    float num1018;
                    npc->local_ai[3] = 1.0f;
                    num1015 = (float)tr_rng_next_range(&sim->main_rand, 5, 151, 24582u) * 0.01f;
                    num1016 = tr_rng_next_range(&sim->main_rand, -100, 101, 24583u);
                    num1017 = tr_rng_next_range(&sim->main_rand, -100, 101, 24584u);
                    num1018 = num1015 / (float)sqrt((double)(num1016 * num1016 + num1017 * num1017));
                    num1008 = (float)num1016 * num1018;
                    num1009 = (float)num1017 * num1018;
                }
            }
            npc->net_update = 1;
        }
    }

    npc->scale = npc->ai[3];
    if (type == 677) {
        rc = type_677_bounds_and_flee(sim, npc, &num1008, &num1009);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = glow_timer(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num1024 = 80;
    npc->velocity.x = (npc->velocity.x * (float)(num1024 - 1) + num1008) / (float)num1024;
    npc->velocity.y = (npc->velocity.y * (float)(num1024 - 1) + num1009) / (float)num1024;
    rc = avoid_water_and_tiles(sim, npc, &num1009);
    if (rc != TR_TICK_OK)
        return rc;

    if (npc->collide_x) {
        num1008 = (!(npc->velocity.x < 0.0f)) ? tr_zero_minus_abs_f(num1008) : fabsf(num1008);
        npc->velocity.x *= -0.2f;
    }

    if (type == 677)
        npc->rotation = npc->velocity.x * 0.3f;

    if (npc->velocity.x < 0.0f)
        npc->direction = -1;
    if (npc->velocity.x > 0.0f)
        npc->direction = 1;

    npc->ai[0] = num1008;
    npc->ai[1] = num1009;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style64(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame fireflies. NPC.cs 55228-55252. */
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
    if (!tr_npc_style64_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-64 type NPC.cs 55228");
    }

    if (type == 677) {
        /* NPC.cs 55244-55252. The second += is in the if condition. */
        npc->sprite_direction = npc->direction;
        npc->frame_counter += 1.0;
        if ((npc->frame_counter += 1.0) >= 6.0) {
            npc->frame_counter = 0.0;
            if (++npc->frame.y >= 5)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }

    /* Types 355, 358, 654. NPC.cs 55228-55243. */
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter < 4.0) {
        npc->frame.y = 0;
    } else {
        npc->frame.y = num;
        if (npc->frame_counter >= 7.0)
            npc->frame_counter = 0.0;
    }
    if (npc->local_ai[2] <= 0.0f)
        npc->frame.y += num * 2;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
