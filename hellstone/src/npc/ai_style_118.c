/* Exact port of NPC.AI_118_Seahorses.
 * Oracle: NPC.cs 32022-32023 / 35039-35085. Census ai_styles.json style=118.
 * Types 626 Seahorse and 627 Gold Seahorse. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style118_types[] = {
    626, 627
};

static const float k_pi_f = (float)3.14159265358979323846;

int tr_npc_style118_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style118_types) / sizeof(k_style118_types[0]); i++) {
        if (k_style118_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181-184. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static tr_tick_vec2_t rot_vec2(float ang)
{
    /* Utils.ToRotationVector2. Utils.cs 964. */
    tr_tick_vec2_t v;
    v.x = (float)cos((double)ang);
    v.y = (float)sin((double)ang);
    return v;
}

static float to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t max_x, int32_t max_y,
                           int32_t x, int32_t y)
{
    /* Framing.GetTileSafely. Framing.cs 411-421. Out of world is liquid 0. */
    if (!w || !w->liquid)
        return 0;
    if (!tr_worldgen_in_world(x, y, 0, max_x, max_y))
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static int get_water_line_iterate(const tr_world_t *w, int32_t max_x, int32_t max_y,
                                  int32_t x, int32_t y, float *out_h)
{
    /* Collision.GetWaterLineIterate. Collision.cs 1117-1134. */
    int32_t above;

    *out_h = 0.0f;
    while (y > 0 && tile_liquid(w, max_x, max_y, x, y) > 0)
        y--;
    y++;
    if (tile_liquid(w, max_x, max_y, x, y) > 0) {
        above = (int32_t)tile_liquid(w, max_x, max_y, x, y - 1);
        *out_h = (float)(y * 16) - (float)(above / 16);
        return 1;
    }
    return 0;
}

int tr_npc_ai_style_118(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    const tr_world_t *w;
    int32_t type;
    int32_t tx;
    int32_t ty;
    float water_line;
    int flag;
    int flag2;
    float num;
    tr_tick_vec2_t heading;
    tr_tick_vec2_t v;
    float len;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_118 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_118 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style118_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=118 NPC.cs 35039",
                                (int)type);

    w = &sim->ck->world;

    /* NPC.cs 35041. */
    npc->no_gravity = npc->wet;

    /* Center.ToTileCoordinates. Utils.cs 1035. Entity.Center uses width/2. */
    tx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) >> 4;
    ty = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) >> 4;
    (void)get_water_line_iterate(w, sim->world.max_tiles_x, sim->world.max_tiles_y,
                                 tx, ty, &water_line);
    /* NPC.cs 35043. Top.Y is position.Y. Entity.cs Top. */
    flag = (water_line > 0.0f && npc->position.y - water_line < 20.0f) ? 1 : 0;

    if (!npc->wet) {
        /* NPC.cs 35044-35048. */
        if (npc->velocity.y == 0.0f)
            npc->velocity.x *= 0.95f;
        npc->rotation += (npc->velocity.x + npc->velocity.y) / 2.0f * 0.05f;
    } else {
        /* NPC.cs 35050-35069. */
        npc->ai[1] -= 1.0f;
        if (npc->ai[1] <= 0.0f) {
            heading = rot_vec2(npc->ai[0]);
            npc->velocity.x += heading.x * 0.06f;
            npc->velocity.y += heading.y * 0.06f;
            num = vec2_len(npc->velocity.x, npc->velocity.y);
            if (num > 3.0f || num < -3.0f) {
                /* Math.Min(3f, Math.Max(-3f, velocity.X)). NPC.cs 35056. */
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x = -3.0f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x = 3.0f;
                npc->ai[1] = (float)tr_rng_next_range(&sim->main_rand, 450, 600,
                                                      35058u);
                npc->ai[0] = (float)tr_rng_next_double(&sim->main_rand, 35059u)
                    * (k_pi_f * 2.0f);
                if (flag && npc->ai[0] > k_pi_f)
                    npc->ai[0] -= k_pi_f;
                npc->net_update = 1;
            }
        } else {
            npc->velocity.x *= 0.95f;
            npc->velocity.y *= 0.95f;
        }
        npc->rotation = npc->velocity.x * 0.1f;
    }

    /* NPC.cs 35072-35084. */
    flag2 = (npc->collide_y && npc->wet && (!flag || npc->velocity.y < 0.0f)) ? 1 : 0;
    if (npc->collide_x || flag2) {
        v = rot_vec2(npc->ai[0]);
        if (npc->collide_x)
            v.x *= -1.0f;
        if (flag2)
            v.y *= -1.0f;
        npc->ai[0] = to_rotation(v.x, v.y);
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        heading = rot_vec2(npc->ai[0]);
        npc->velocity.x = heading.x * len;
        npc->velocity.y = heading.y * len;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style118(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    float len;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame types 626/627. NPC.cs 58276-58305. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style118_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-118 type NPC.cs 58276");
    }
    if (npc->velocity.x != 0.0f)
        npc->sprite_direction = (!(npc->velocity.x < 0.0f)) ? 1 : -1;
    if (npc->is_a_bestiary_icon_dummy) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 5.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y > num * 5)
            npc->frame.y = 0;
    } else if (!npc->wet) {
        npc->frame.y = 0;
    } else {
        len = vec2_len(npc->velocity.x, npc->velocity.y);
        if (len > 0.15f)
            npc->frame.y = num * 3;
        else if (len > 0.05f)
            npc->frame.y = num * 2;
        else if (len > 0.025f)
            npc->frame.y = num;
        else
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
