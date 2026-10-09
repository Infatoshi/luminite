/* Exact port of NPC.AI_065_Butterflies.
 * Oracle: NPC.cs 24739-24740 dispatch, body 33106-33302.
 * Census ai_styles.json style=65 types 356, 444, 653, 661. */

#include "terraria/npc/npc_ai.h"

#include "terraria/checkpoint.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style65_types[] = {
    356, 444, 653, 661
};

int tr_npc_style65_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style65_types) / sizeof(k_style65_types[0]); i++) {
        if (k_style65_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y)) return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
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

static float vec2_length(float x, float y)
{
    return (float)sqrt((double)(x * x + y * y));
}

static int rect_float_intersect(float ax, float ay, float aw, float ah,
                                float bx, float by, float bw, float bh)
{
    /* Utils.FloatIntersect. Utils.cs 577-582. */
    if (ax > bx + bw || ay > by + bh || ax + aw < bx || ay + ah < by)
        return 0;
    return 1;
}

static float rect_distance_point(int32_t rx, int32_t ry, int32_t rw, int32_t rh,
                                 float px, float py)
{
    float left = (float)rx;
    float top = (float)ry;
    float right = (float)(rx + rw);
    float bottom = (float)(ry + rh);
    float dx;
    float dy;

    /* Utils.Distance(Rectangle, Vector2). Utils.cs 869-898. */
    if (rect_float_intersect(left, top, (float)rw, (float)rh, px, py, 0.0f, 0.0f))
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
        if (py < top) {
            dx = px - left;
            dy = py - top;
            return vec2_length(dx, dy);
        }
        dx = px - left;
        dy = py - bottom;
        return vec2_length(dx, dy);
    }
    if (py < top) {
        dx = px - right;
        dy = py - top;
        return vec2_length(dx, dy);
    }
    dx = px - right;
    dy = py - bottom;
    return vec2_length(dx, dy);
}

static void vec2_normalize(float x, float y, float *ox, float *oy)
{
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    float inv = 1.0f / vec2_length(x, y);
    *ox = x * inv;
    *oy = y * inv;
}

static int vec2_is_zero(float x, float y)
{
    return x == 0.0f && y == 0.0f;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec2_safe_normalize(float x, float y, float defx, float defy,
                                float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046-1051. */
    if (vec2_is_zero(x, y) || vec2_has_nans(x, y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec2_normalize(x, y, ox, oy);
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name) return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name) return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static int dust_sentinel_write(tr_tick_sim_t *sim, float vx_scale, float vy_scale)
{
    tr_ck_value_t *dusts;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    int sec;

    /* Dust.NewDust off-screen cull returns 6000 without RNG. Dust.cs 164. */
    if (!sim->ck) return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    slot = &dusts->u.seq.items[6000];
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= vx_scale;
        f->u.vec2.y *= vy_scale;
    }
    return TR_TICK_OK;
}

static int dust_offscreen(const tr_tick_sim_t *sim, float px, float py)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    /* Dust.NewDust. Dust.cs 145-165. */
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(px);
    vy = tr_f32_to_i32(py);
    return !rect_intersects(rx, ry, rw, rh, vx, vy, 10, 10);
}

static int butterfly_color_roll(int32_t num16)
{
    /* NPC.cs 33173 nested ternary. */
    int32_t num8 = 0;
    int32_t num9 = 4;
    int32_t num10 = 6;
    int32_t num11 = 3;
    int32_t num12 = 7;
    int32_t num13 = 2;
    int32_t num14 = 1;
    int32_t num15 = 5;

    if (num16 == 0)
        return num15;
    if (num16 < 3)
        return num14;
    if (num16 < 9)
        return num13;
    if (num16 < 19)
        return num12;
    if (num16 < 34)
        return num11;
    if (num16 < 53)
        return num10;
    if (num16 >= 75)
        return num8;
    return num9;
}

int tr_npc_ai_style_065(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num;
    float num2;
    int32_t type;
    int rc;
    const tr_world_t *w;
    int32_t num26;
    tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_065 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_065 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style65_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=65 NPC.cs 24739",
                                (int)type);

    num = npc->ai[0];
    num2 = npc->ai[1];

    /* NPC.cs 33110-33160. Prismatic Lacewing. */
    if (type == 661)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_065 type 661 NPC.cs 33110");

    if (sim->world.net_mode != 1) {
        if (npc->ai[2] == 0.0f && type != 661) {
            int32_t num16 = tr_rng_next_max(&sim->main_rand, 100, 33175u);
            num16 = butterfly_color_roll(num16);
            npc->ai[2] = (float)(1 + num16);
        }

        if (npc->ai[3] == 0.0f)
            npc->ai[3] = (float)tr_rng_next_range(&sim->main_rand, 75, 111, 33178u)
                * 0.01f;

        npc->local_ai[0] -= 1.0f;
        if (npc->local_ai[0] <= 0.0f) {
            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand, 90, 240, 33182u);
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_065 target NPC.cs 33184");
            {
                float num17 = fabsf(npc_center_x(npc) - player_center_x(pl));
                if (num17 > 700.0f && npc->local_ai[3] == 0.0f) {
                    float num18 = (float)tr_rng_next_range(&sim->main_rand, 50, 151, 33187u)
                        * 0.01f;
                    int32_t num19;
                    int32_t num20;
                    float num21;
                    if (num17 > 1000.0f)
                        num18 = (float)tr_rng_next_range(&sim->main_rand, 150, 201, 33189u)
                            * 0.01f;
                    else if (num17 > 850.0f)
                        num18 = (float)tr_rng_next_range(&sim->main_rand, 100, 151, 33190u)
                            * 0.01f;

                    num19 = npc->direction * tr_rng_next_range(&sim->main_rand, 100, 251, 33192u);
                    num20 = tr_rng_next_range(&sim->main_rand, -50, 51, 33193u);
                    if (npc->position.y > pl->position.y - 100.0f)
                        num20 -= tr_rng_next_range(&sim->main_rand, 100, 251, 33195u);

                    num21 = num18 / (float)sqrt((double)(num19 * num19 + num20 * num20));
                    num = (float)num19 * num21;
                    num2 = (float)num20 * num21;
                } else {
                    float num22;
                    int32_t num23;
                    int32_t num24;
                    float num25;
                    npc->local_ai[3] = 1.0f;
                    num22 = (float)tr_rng_next_range(&sim->main_rand, 26, 301, 33203u)
                        * 0.01f;
                    num23 = tr_rng_next_range(&sim->main_rand, -100, 101, 33204u);
                    num24 = tr_rng_next_range(&sim->main_rand, -100, 101, 33205u);
                    num25 = num22 / (float)sqrt((double)(num23 * num23 + num24 * num24));
                    num = (float)num23 * num25;
                    num2 = (float)num24 * num25;
                }
            }
            npc->net_update = 1;
        }
    }

    npc->scale = npc->ai[3];
    num26 = 60;
    npc->velocity.x = (npc->velocity.x * (float)(num26 - 1) + num) / (float)num26;
    npc->velocity.y = (npc->velocity.y * (float)(num26 - 1) + num2) / (float)num26;

    w = &sim->ck->world;
    if (npc->velocity.y > 0.0f) {
        int32_t num27 = 3;
        int32_t num28 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        int32_t num29 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        int32_t j;
        for (j = num29; j < num29 + num27; j++) {
            int sol;
            if (!tile_in(w, num28, j))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_065 tile OOB NPC.cs 33224");
            sol = 0;
            if (tile_nactive(w, num28, j)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num28, j));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 33225");
            }
            if (sol || tile_liquid(w, num28, j) > 0) {
                num2 *= -1.0f;
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.9f;
            }
        }
    }

    if (npc->velocity.y < 0.0f) {
        int32_t num30 = 30;
        int flag2 = 0;
        int32_t num31 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        int32_t num32 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        int32_t k;
        for (k = num32; k < num32 + num30; k++) {
            int sol;
            if (!tile_in(w, num31, k))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_065 tile OOB NPC.cs 33238");
            sol = 0;
            if (tile_nactive(w, num31, k)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num31, k));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 33238");
            }
            if (sol)
                flag2 = 1;
        }
        if (!flag2) {
            num2 *= -1.0f;
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
        }
    }

    if (npc->local_ai[1] > 0.0f) {
        npc->local_ai[1] -= 1.0f;
    } else {
        float num33 = 0.0f;
        float zx = 0.0f;
        float zy = 0.0f;
        int32_t l;
        int32_t n;

        npc->local_ai[1] = 15.0f;
        if (type == 661)
            npc->local_ai[1] = 10.0f;

        n = sim->npc_count;
        if (n > 200) n = 200;
        if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
        for (l = 0; l < 200; l++) {
            tr_tick_npc_t *other;
            float dist;
            float dx;
            float dy;
            float nx;
            float ny;
            int32_t hx;
            int32_t hy;
            if (l >= n)
                continue;
            other = &sim->npcs[l];
            if (!other->active || other->damage <= 0 || other->friendly)
                continue;
            hx = tr_f32_to_i32(other->position.x);
            hy = tr_f32_to_i32(other->position.y);
            dist = rect_distance_point(hx, hy, other->width, other->height,
                                       npc_center_x(npc), npc_center_y(npc));
            if (dist > 100.0f)
                continue;
            num33 += 1.0f;
            dx = npc_center_x(npc) - npc_center_x(other);
            dy = npc_center_y(npc) - npc_center_y(other);
            vec2_normalize(dx, dy, &nx, &ny);
            zx += nx;
            zy += ny;
        }
        if (num33 > 0.0f) {
            float len;
            /* FNA Vector2 / float multiplies by 1 / divider. */
            {
                float inv_div = 1.0f / num33;
                zx *= inv_div;
                zy *= inv_div;
            }
            zx *= 2.0f;
            zy *= 2.0f;
            npc->velocity.x += zx;
            npc->velocity.y += zy;
            len = vec2_length(npc->velocity.x, npc->velocity.y);
            if (len > 16.0f) {
                float nx;
                float ny;
                vec2_safe_normalize(npc->velocity.x, npc->velocity.y, 0.0f, 0.0f,
                                    &nx, &ny);
                npc->velocity.x = nx * 16.0f;
                npc->velocity.y = ny * 16.0f;
            }
        }
    }

    if (npc->collide_x) {
        num = (!(npc->velocity.x < 0.0f)) ? tr_zero_minus_abs_f(num) : fabsf(num);
        npc->velocity.x *= -0.2f;
    }

    if (npc->velocity.x < 0.0f)
        npc->direction = -1;
    if (npc->velocity.x > 0.0f)
        npc->direction = 1;

    npc->ai[0] = num;
    npc->ai[1] = num2;
    if (type == 356)
        npc->catch_item = tr_f32_to_i32(1994.0f + npc->ai[2] - 1.0f);

    if (type == 653) {
        float px;
        float py;
        /* Lighting.AddLight is presentation. NPC.cs 33294. */
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        px = npc->position.x;
        py = npc->position.y;
        if (tr_rng_next_max(&sim->main_rand, 60, 33295u) == 0) {
            if (!dust_offscreen(sim, px, py)) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_065 Dust.NewDust NPC.cs 33296");
            }
            rc = dust_sentinel_write(sim, 0.0f, 0.0f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    return TR_TICK_OK;
}
