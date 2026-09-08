/* Exact port of NPC.AI_116_WaterStriders.
 * Oracle: NPC.cs 32015-32018 / 35439-35487. Census ai_styles.json style=116. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style116_types[] = {
    612, 613
};

int tr_npc_style116_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style116_types) / sizeof(k_style116_types[0]); i++) {
        if (k_style116_types[i] == type)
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

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

/* Collision.GetWaterLine. Collision.cs 1076-1112.
 * Returns 1 on a line, 0 if none, -1 if Tilemap would throw. */
static int get_water_line(tr_tick_sim_t *sim, int32_t x, int32_t y, float *out_h)
{
    const tr_world_t *w;
    uint8_t liq;

    *out_h = 0.0f;
    if (!sim || !sim->ck)
        return -1;
    w = &sim->ck->world;
    if (!w || !w->liquid)
        return -1;
    if (!tile_in(w, x, y - 2) || !tile_in(w, x, y - 1)
        || !tile_in(w, x, y) || !tile_in(w, x, y + 1))
        return -1;
    if (tile_liquid(w, x, y - 2) > 0)
        return 0;
    liq = tile_liquid(w, x, y - 1);
    if (liq > 0) {
        *out_h = (float)(y * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    liq = tile_liquid(w, x, y);
    if (liq > 0) {
        *out_h = (float)((y + 1) * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    liq = tile_liquid(w, x, y + 1);
    if (liq > 0) {
        *out_h = (float)((y + 2) * 16) - (float)((int32_t)liq / 16);
        return 1;
    }
    return 0;
}

int tr_npc_ai_style_116(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag;
    int have_line;
    float water_line_height;
    float num;
    float cap;
    int32_t tx;
    int32_t ty;
    int32_t num2;
    int flag2;
    int flag3;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_116 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_116 has no checkpoint");
    if (!tr_npc_style116_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=116 NPC.cs 35439",
                                (int)npc->type);

    /* NPC.cs 35441-35459. */
    flag = 0;
    /* Utils.ToTileCoordinates: (int)vec >> 4. Utils.cs 1035. */
    tx = tr_f32_to_i32(npc_center_x(npc)) >> 4;
    ty = tr_f32_to_i32(npc_center_y(npc)) >> 4;
    have_line = get_water_line(sim, tx, ty, &water_line_height);
    if (have_line < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GetWaterLine OOB Collision.cs 1076");
    if (have_line) {
        num = npc->position.y + (float)npc->height - 1.0f;
        if (npc_center_y(npc) > water_line_height) {
            npc->velocity.y -= 0.8f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
            if (num + npc->velocity.y < water_line_height)
                npc->velocity.y = water_line_height - num;
        } else {
            /* MathHelper.Min. */
            cap = water_line_height - num;
            if (!(npc->velocity.y < cap))
                npc->velocity.y = cap;
            flag = 1;
        }
    } else if (npc->wet) {
        npc->velocity.y -= 0.2f;
    }

    if (tr_f32_to_i32(npc->ai[0]) != 0)
        return TR_TICK_OK;

    npc->ai[1] += 1.0f;
    npc->velocity.x *= 0.9f;
    if (npc->velocity.y == 0.0f)
        npc->velocity.x *= 0.6f;

    flag2 = npc->wet || flag;
    flag3 = flag2 || npc->velocity.y == 0.0f;
    num2 = tr_rng_next_range(&sim->main_rand, 120, 241, 35470u);
    if (!flag2)
        num2 = tr_rng_next_range(&sim->main_rand, 60, 241, 35472u);

    if (!flag3 || !(npc->ai[1] >= (float)num2))
        return TR_TICK_OK;

    npc->ai[1] = 0.0f;
    /* Utils.NextFloatDirection. Utils.cs 755. */
    npc->velocity.x = ((float)tr_rng_next_double(&sim->main_rand, 35478u) * 2.0f
                       - 1.0f) * 5.0f;
    npc->net_update = 1;
    if (!flag2) {
        if (npc->velocity.y == 0.0f)
            npc->velocity.y = -2.0f;
        npc->ai[1] = 60.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style116(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int flag5;
    int32_t num68;
    int flag6;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame water strider types 612-613. NPC.cs 53013-53064. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style116_supported_type(type) || type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-116 type NPC.cs 53013");
    }
    if (npc->is_a_bestiary_icon_dummy) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame bestiary dummy NPC.cs 53015");
    }

    flag5 = 1;
    if (npc->frame.y == 0 && tr_rng_next_max(&sim->main_rand, 180, 53026u) != 0)
        flag5 = 0;
    if (flag5)
        npc->frame_counter += 1.0;

    if (npc->velocity.x != 0.0f)
        npc->sprite_direction = (npc->velocity.x > 0.0f) ? 1 : -1;

    num68 = 10;
    flag6 = fabsf(npc->velocity.x) > 1.0f;
    if (npc->ai[1] == 1.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 4;
    }
    if (fabsf(npc->velocity.y) > 0.1f || flag6) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 4;
    } else if (npc->frame.y == 0) {
        num68 = 2;
    }
    if (npc->frame.y == num * 4) {
        num68 = 60;
        if (!flag6)
            num68 = 2;
    }
    if (npc->frame_counter >= (double)num68) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->frame.y / num >= 5)
            npc->frame.y = 0;
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
