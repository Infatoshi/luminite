/* Exact port of the inline aiStyle 103 body (sand sharks).
 * Oracle: NPC.cs 31560-31709. Census ai_styles.json style=103.
 * Types: 542 Sand Shark, 543 Bone Biter, 544 Flesh Reaver, 545 Crystal
 * Thresher. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style103_types[] = {
    542, 543, 544, 545
};

int tr_npc_style103_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style103_types) / sizeof(k_style103_types[0]); i++) {
        if (k_style103_types[i] == type)
            return 1;
    }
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
    if (!tile_in(w, x, y) || !w->liquid)
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

/* Conversion.Sand / Sandstone / HardenedSand. NPC.cs 31568. */
static int tile_is_sand(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;
    if (!tile_nactive(w, x, y))
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    return tr_tile_sets_conversion_sand(type)
        || tr_tile_sets_conversion_sandstone(type)
        || tr_tile_sets_conversion_hardened_sand(type);
}

/* Utils.ToTileCoordinates. Utils.cs 1035: (int)x >> 4. */
static int32_t to_tile(float v)
{
    return tr_f32_to_i32(v) >> 4;
}

static int math_sign_f32(float v)
{
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static int vec2_has_nans(float x, float y)
{
    /* Utils.HasNaNs. Utils.cs 997-1002. */
    if (!isnan(x))
        return isnan(y);
    return 1;
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    float len2 = (x * x) + (y * y);
    float inv = 1.0f / (float)sqrt((double)len2);
    *out_x = x * inv;
    *out_y = y * inv;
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

static void npc_center(const tr_tick_npc_t *npc, float *out_x, float *out_y)
{
    *out_x = npc->position.x + (float)(npc->width / 2);
    *out_y = npc->position.y + (float)(npc->height / 2);
}

static float npc_distance(const tr_tick_npc_t *npc, float other_x, float other_y)
{
    /* Entity.Distance. Entity.cs 179. */
    float cx;
    float cy;
    float v1;
    float v2;
    npc_center(npc, &cx, &cy);
    v1 = cx - other_x;
    v2 = cy - other_y;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void npc_direction_to(const tr_tick_npc_t *npc, float dest_x, float dest_y,
                             float *out_x, float *out_y)
{
    /* Entity.DirectionTo. Entity.cs 181. Vector2.Normalize. */
    float cx;
    float cy;
    npc_center(npc, &cx, &cy);
    vec2_normalize(dest_x - cx, dest_y - cy, out_x, out_y);
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim)
        return NULL;
    if (i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return &sim->players[0];
    return &sim->players[i];
}

int tr_npc_ai_style_103(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int flag108;
    int flag109;
    int flag110;
    int flag111;
    const tr_world_t *w;
    const tr_tick_player_t *pl;
    int32_t ti;
    int32_t ptx;
    int32_t pty;
    float cx;
    float cy;
    float vector308_x;
    float vector308_y;
    float dist;
    int32_t num1583;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_103 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_103 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style103_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=103 NPC.cs 31561",
                                (int)type);

    w = &sim->ck->world;

    /* NPC.cs 31562-31563. */
    if (npc->direction == 0) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 31565-31569. Center.ToTileCoordinates, nactive sand sets, wet. */
    npc_center(npc, &cx, &cy);
    ptx = to_tile(cx);
    pty = to_tile(cy);
    flag108 = tile_is_sand(w, ptx, pty);
    flag108 |= npc->wet ? 1 : 0;

    flag109 = 0;
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    /* Rectangle.Center.ToVector2. NPC.cs 31572. */
    vector308_x = (float)(npc->target_rect.x + npc->target_rect.w / 2);
    vector308_y = (float)(npc->target_rect.y + npc->target_rect.h / 2);
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_103 target NPC.cs 31573");
    dist = npc_distance(npc, vector308_x, vector308_y);
    if (pl->velocity.y > -0.1f && !pl->dead && dist > 150.0f)
        flag109 = 1;

    /* NPC.cs 31576-31580. */
    if (npc->local_ai[0] == -1.0f && !flag108)
        npc->local_ai[0] = 20.0f;
    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;

    if (flag108) {
        if (npc->sound_delay == 0) {
            /* NPC.cs 31583-31591. PlaySound is presentation under dedServ. */
            float num1581 = dist / 40.0f;
            if (num1581 < 10.0f)
                num1581 = 10.0f;
            if (num1581 > 20.0f)
                num1581 = 20.0f;
            npc->sound_delay = tr_f32_to_i32(num1581);
        }

        flag110 = 0;
        /* NPC.cs 31597-31600. Center + (0, 24), then (pt.X, pt.Y - 2). */
        ptx = to_tile(cx + 0.0f);
        pty = to_tile(cy + 24.0f);
        if (tile_is_sand(w, ptx, pty - 2))
            flag110 = 1;
        npc->ai[1] = flag110 ? 1.0f : 0.0f;

        if (npc->ai[2] < 30.0f)
            npc->ai[2] += 1.0f;

        if (flag109) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->velocity.x += (float)npc->direction * 0.15f;
            npc->velocity.y += (float)npc->direction_y * 0.15f;
            if (npc->velocity.x > 5.0f)
                npc->velocity.x = 5.0f;
            if (npc->velocity.x < -5.0f)
                npc->velocity.x = -5.0f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
            if (npc->velocity.y < -3.0f)
                npc->velocity.y = -3.0f;

            {
                /* NPC.cs 31622-31627. */
                float nx;
                float ny;
                float size_len;
                float vec4_x;
                float vec4_y;
                vec2_safe_normalize(npc->velocity.x, npc->velocity.y, 0.0f, 0.0f,
                                    &nx, &ny);
                size_len = (float)sqrt((double)(((float)npc->width * (float)npc->width)
                    + ((float)npc->height * (float)npc->height)));
                vec4_x = cx + nx * (size_len / 2.0f) + npc->velocity.x;
                vec4_y = cy + ny * (size_len / 2.0f) + npc->velocity.y;
                ptx = to_tile(vec4_x);
                pty = to_tile(vec4_y);
                flag111 = tile_is_sand(w, ptx, pty);
                if (!flag111 && npc->wet)
                    flag111 = tile_liquid(w, ptx, pty) > 0 ? 1 : 0;
            }

            num1583 = 400;
            if (sim->world.remix_world)
                num1583 = 700;

            if (!flag111 && math_sign_f32(npc->velocity.x) == npc->direction
                && dist < (float)num1583
                && (npc->ai[2] >= 30.0f || npc->ai[2] < 0.0f)) {
                /* NPC.cs 31634-31641. PlaySound skipped under dedServ. */
                if (npc->local_ai[0] == 0.0f)
                    npc->local_ai[0] = -1.0f;
                npc->ai[2] = -30.0f;
                {
                    float dx;
                    float dy;
                    npc_direction_to(npc, vector308_x, vector308_y - 80.0f, &dx, &dy);
                    npc->velocity.x = dx * 12.0f;
                    npc->velocity.y = dy * 12.0f;
                }
            }
        } else {
            /* NPC.cs 31644-31682. */
            if (npc->collide_x) {
                npc->velocity.x *= -1.0f;
                npc->direction *= -1;
                npc->net_update = 1;
            }
            if (npc->collide_y) {
                npc->net_update = 1;
                npc->velocity.y *= -1.0f;
                npc->direction_y = math_sign_f32(npc->velocity.y);
                npc->ai[0] = (float)npc->direction_y;
            }

            npc->velocity.x += (float)npc->direction * 0.1f;
            if (npc->velocity.x < -6.0f || npc->velocity.x > 6.0f)
                npc->velocity.x *= 0.95f;

            if (flag110)
                npc->ai[0] = -1.0f;
            else
                npc->ai[0] = 1.0f;

            if (npc->ai[0] == -1.0f) {
                npc->velocity.y -= 0.01f;
                if (npc->velocity.y < -0.06f)
                    npc->ai[0] = 1.0f;
            } else {
                npc->velocity.y += 0.01f;
                if (npc->velocity.y > 0.06f)
                    npc->ai[0] = -1.0f;
            }

            if (npc->velocity.y > 0.4f || npc->velocity.y < -0.4f)
                npc->velocity.y *= 0.95f;
        }
    } else {
        /* Out of sand. NPC.cs 31685-31700. */
        if (npc->velocity.y == 0.0f) {
            if (flag109) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            npc->velocity.x += (float)npc->direction * 0.1f;
            if (npc->velocity.x < -1.0f || npc->velocity.x > 1.0f)
                npc->velocity.x *= 0.95f;
        }
        npc->velocity.y += 0.3f;
        if (npc->velocity.y > 10.0f)
            npc->velocity.y = 10.0f;
        npc->ai[0] = 1.0f;
    }

    /* NPC.cs 31703-31708. */
    npc->rotation = npc->velocity.y * (float)npc->direction * 0.1f;
    if (npc->rotation < -0.2f)
        npc->rotation = -0.2f;
    if (npc->rotation > 0.2f)
        npc->rotation = 0.2f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style103(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame types 542-545. NPC.cs 56676-56685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style103_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-103 type NPC.cs 56676");
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 16.0)
        npc->frame_counter = 0.0;
    npc->frame.y = num * tr_f64_to_i32(npc->frame_counter / 4.0);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
