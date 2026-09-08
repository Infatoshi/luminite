/* Exact port of NPC.AI_122_PirateGhost.
 * Oracle: NPC.cs 32033-32036 / 33059-33095. Census ai_styles.json style=122.
 * Type 662 Pirate's Curse. Unknown types fail closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"

#include <math.h>

static const int32_t k_style122_types[] = {
    662
};

int tr_npc_style122_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style122_types) / sizeof(k_style122_types[0]); i++) {
        if (k_style122_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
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
    float inv;
    if ((x == 0.0f && y == 0.0f) || vec2_has_nans(x, y)) {
        *out_x = def_x;
        *out_y = def_y;
        return;
    }
    inv = 1.0f / vec2_len(x, y);
    *out_x = x * inv;
    *out_y = y * inv;
}

static void vec2_move_towards(float cur_x, float cur_y, float tgt_x, float tgt_y,
                              float max_move, float *out_x, float *out_y)
{
    /* Utils.MoveTowards. Utils.cs 1022-1028. */
    float vx = tgt_x - cur_x;
    float vy = tgt_y - cur_y;
    float nx;
    float ny;
    if (vec2_len(vx, vy) < max_move) {
        *out_x = tgt_x;
        *out_y = tgt_y;
        return;
    }
    vec2_safe_normalize(vx, vy, 0.0f, 0.0f, &nx, &ny);
    *out_x = cur_x + nx * max_move;
    *out_y = cur_y + ny * max_move;
}

static int32_t clamp_i32(int32_t value, int32_t lo, int32_t hi)
{
    /* Utils.Clamp<T>. Utils.cs 116-125. */
    if (value > hi)
        return hi;
    if (value < lo)
        return lo;
    return value;
}

static int has_valid_player_target(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t ti;
    tr_tick_player_t *pl;

    /* NPC.HasValidTarget / HasPlayerTarget. NPC.cs 795-815. */
    if (npc->target < 0 || npc->target >= 255)
        return 0;
    ti = npc->target;
    if (ti >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[ti];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

int tr_npc_ai_style_122(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t ti;
    int32_t k;
    int32_t n;
    tr_tick_player_t *pl;
    float tgt_cx;
    float tgt_cy;
    float dx;
    float dy;
    float want_x;
    float want_y;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_122 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_122 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style122_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=122 NPC.cs 33059",
                                (int)type);

    /* NPC.cs 33061-33064. PlaySound is a TML no-op (SoundEngine.TML.cs 36-38)
     * and is suppressed under dedServ with no RNG. */
    if (npc->local_ai[0] == 0.0f)
        npc->local_ai[0] = 1.0f;

    /* GetTargetData. NPC.cs 33066 / 983-991. NPC targets stay fail-closed. */
    if (npc->target >= 300)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_122 NPC target NPC.cs 33066");

    if (!has_valid_player_target(sim, npc)) {
        /* NPC.cs 33067-33070. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (npc->target >= 300)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_122 NPC target NPC.cs 33069");
    }

    if (!has_valid_player_target(sim, npc)) {
        /* NPC.cs 33072-33078. */
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
        npc->alpha = clamp_i32(npc->alpha + 5, 0, 255);
        if (npc->alpha >= 255)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented StrikeNPCNoInteraction NPC.cs 33076");
        return TR_TICK_OK;
    }

    /* NPC.cs 33081-33083. NPCAimedTarget.Center uses Size/2f. */
    npc->alpha = clamp_i32(npc->alpha - 5, 0, 255);
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    tgt_cx = pl->position.x + (float)pl->width / 2.0f;
    tgt_cy = pl->position.y + (float)pl->height / 2.0f;
    dx = tgt_cx - npc_center_x(npc);
    dy = tgt_cy - npc_center_y(npc);
    vec2_move_towards(0.0f, 0.0f, dx, dy, 4.0f, &want_x, &want_y);
    vec2_move_towards(npc->velocity.x, npc->velocity.y, want_x, want_y,
                      2.0f / 15.0f, &npc->velocity.x, &npc->velocity.y);

    /* NPC.cs 33084-33094. Same-type separation. */
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < 200; k++) {
        tr_tick_npc_t *other;
        float ox;
        float oy;
        float len;
        float nx;
        float ny;
        if (k == npc->who_am_i)
            continue;
        if (k >= n)
            continue;
        other = &sim->npcs[k];
        if (!other->active || other->type != type)
            continue;
        ox = npc_center_x(other) - npc_center_x(npc);
        oy = npc_center_y(other) - npc_center_y(npc);
        len = vec2_len(ox, oy);
        if (len < 50.0f) {
            vec2_safe_normalize(ox, oy, 0.0f, 0.0f, &nx, &ny);
            nx *= 0.1f;
            ny *= 0.1f;
            npc->velocity.x -= nx;
            npc->velocity.y -= ny;
            npc->velocity.x -= nx * 1.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style122(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t num292 = 6;
    int32_t num293;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 662 shares the bat/ghost group. NPC.cs 56733-56789. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style122_supported_type(type) || type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-122 type NPC.cs 56746");
    }
    if (npc->velocity.x > 0.0f)
        npc->sprite_direction = 1;
    if (npc->velocity.x < 0.0f)
        npc->sprite_direction = -1;
    npc->rotation = npc->velocity.x * 0.1f;
    npc->frame_counter += 1.0;
    num293 = sim->world.npc_frame_count[type];
    if (npc->frame_counter >= (double)num292) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y >= num * num293)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
