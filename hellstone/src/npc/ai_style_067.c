/* Exact port of the inline aiStyle 67 snail body.
 * Oracle: NPC.cs 24819-25046. Census ai_styles.json style=67 Snail.
 * Types: 359 Snail, 360 Glowing Snail, 655 Magma Snail.
 * FindFrame: NPC.cs 54899-54948. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style67_types[] = {
    359, 360, 655
};

int tr_npc_style67_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style67_types) / sizeof(k_style67_types[0]); i++) {
        if (k_style67_types[i] == type)
            return 1;
    }
    return 0;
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

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    /* Tile.topSlope. Tile.cs 342-348. OOB dummy is slope 0. */
    return s == 1 || s == 2;
}

static int tile_bottom_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    /* Tile.bottomSlope. Tile.cs 355-361. */
    return s == 3 || s == 4;
}

static int tile_shimmer(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Tile.shimmer. Tile.cs 420. Packed liquid type is flags & 3. */
    if (!tile_in(w, x, y))
        return 0;
    return (w->liquid[tid(w, x, y)].flags & 3u) == (uint8_t)TR_LIQUID_SHIMMER;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float clamp_f32(float v, float lo, float hi)
{
    /* Microsoft.Xna.Framework.MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

int tr_npc_find_frame_style67(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t num65;
    int32_t num66;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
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
    if (!tr_npc_style67_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-67 type NPC.cs 54899");
    }
    /* VanillaFindFrame snails. NPC.cs 54899-54948. */
    if (npc->velocity.y > 1.0f) {
        npc->frame_counter += 1.0;
        num65 = 6;
        if (npc->frame_counter < (double)num65) {
            npc->frame.y = num * 4;
        } else {
            npc->frame.y = num * 5;
            if (npc->frame_counter >= (double)(num65 * 2 - 1))
                npc->frame_counter = 0.0;
        }
    } else {
        npc->frame_counter += 1.0;
        num66 = 10;
        if (npc->frame_counter < (double)num66) {
            npc->frame.y = 0;
        } else if (npc->frame_counter < (double)(num66 * 2)) {
            npc->frame.y = num;
        } else if (npc->frame_counter < (double)(num66 * 3)) {
            npc->frame.y = num * 2;
        } else if (npc->frame_counter < (double)(num66 * 4)) {
            npc->frame.y = num * 3;
        } else if (npc->frame_counter < (double)(num66 * 5)) {
            npc->frame.y = num * 2;
        } else {
            npc->frame.y = num;
            if (npc->frame_counter >= (double)(num66 * 6 - 1))
                npc->frame_counter = 0.0;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_067(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    const tr_world_t *w;
    int32_t num1037;
    int32_t num1038;
    int32_t num1039;
    int32_t num1040;
    int32_t num1042;
    int32_t num1043;
    float num1041;
    int flag53;
    float num1044;
    float num1045;
    float num1046;
    float num1047;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_067 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_067 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style67_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=67 NPC.cs 24820",
                                (int)type);
    w = &sim->ck->world;

    /* NPC.cs 24821-24828. GetShimmered stays fail-closed. */
    if (sim->world.net_mode != 1) {
        num1037 = tr_f32_to_i32(clamp_f32(
            (float)tr_f32_to_i32(npc_center_x(npc) / 16.0f),
            0.0f, (float)sim->world.max_tiles_x));
        num1038 = tr_f32_to_i32(clamp_f32(
            (float)tr_f32_to_i32(npc_center_y(npc) / 16.0f),
            0.0f, (float)sim->world.max_tiles_y));
        if (tile_shimmer(w, num1037, num1038) && tile_liquid(w, num1037, num1038) > 30)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented GetShimmered NPC.cs 24826");
    }

    if (type == 359) {
        if (npc->ai[3] != 0.0f) {
            npc->scale = npc->ai[3];
            num1039 = tr_f32_to_i32(12.0f * npc->scale);
            num1040 = tr_f32_to_i32(12.0f * npc->scale);
            if (num1039 != npc->width) {
                npc->position.x = npc->position.x + (float)(npc->width / 2)
                    - (float)num1039 - 2.0f;
                npc->width = num1039;
            }
            if (num1040 != npc->height) {
                npc->position.y = npc->position.y + (float)npc->height
                    - (float)num1040;
                npc->height = num1040;
            }
        }
        if (npc->ai[3] == 0.0f && sim->world.net_mode != 1) {
            npc->ai[3] = (float)tr_rng_next_range(&sim->main_rand, 80, 111, 24848u)
                * 0.01f;
            npc->net_update = 1;
        }
    }

    {
        /* NPC.cs 24853-24857. */
        int lrc = TR_TICK_OK;
        if (type == 360)
            lrc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16, (int32_t)(npc->position.y + (float)(npc->height / 2) + 0.0f) / 16, 0.1f, 0.2f, 0.7f);
        if (lrc == TR_TICK_OK && type == 655)
            lrc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16, (int32_t)(npc->position.y + (float)(npc->height / 2) + 0.0f) / 16, 0.6f, 0.3f, 0.1f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    num1041 = 0.3f;
    if (type == 360 || type == 655)
        num1041 = 0.6f;

    if (npc->ai[0] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->direction_y = 1;
        npc->ai[0] = 1.0f;
        if (npc->direction > 0)
            npc->sprite_direction = 1;
    }

    flag53 = 0;
    if (sim->world.net_mode != 1) {
        if (npc->ai[2] == 0.0f && tr_rng_next_max(&sim->main_rand, 7200, 24873u) == 0) {
            npc->ai[2] = 2.0f;
            npc->net_update = 1;
        }
        if (!npc->collide_x && !npc->collide_y) {
            npc->local_ai[3] += 1.0f;
            if (npc->local_ai[3] > 5.0f) {
                npc->ai[2] = 2.0f;
                npc->net_update = 1;
            }
        } else {
            npc->local_ai[3] = 0.0f;
        }
    }

    if (npc->ai[2] > 0.0f) {
        npc->ai[1] = 0.0f;
        npc->ai[0] = 1.0f;
        npc->direction_y = 1;
        if (npc->velocity.y > num1041)
            npc->rotation += (float)npc->direction * 0.1f;
        else
            npc->rotation = 0.0f;

        npc->sprite_direction = npc->direction;
        npc->velocity.x = num1041 * (float)npc->direction;
        npc->no_gravity = 0;
        num1042 = tr_f32_to_i32(npc_center_x(npc)
                                + (float)(npc->width / 2 * -npc->direction)) / 16;
        num1043 = tr_f32_to_i32(npc->position.y + (float)npc->height + 8.0f) / 16;
        /* Main.tile never null in the packed checkpoint; OOB is slope 0. */
        if (!tile_top_slope(w, num1042, num1043) && npc->collide_y)
            npc->ai[2] -= 1.0f;

        num1043 = tr_f32_to_i32(npc->position.y + (float)npc->height - 4.0f) / 16;
        num1042 = tr_f32_to_i32(npc_center_x(npc)
                                + (float)(npc->width / 2 * npc->direction)) / 16;
        if (tile_bottom_slope(w, num1042, num1043))
            npc->direction *= -1;

        if (npc->collide_x && npc->velocity.y == 0.0f) {
            flag53 = 1;
            npc->ai[2] = 0.0f;
            npc->direction_y = -1;
            npc->ai[1] = 1.0f;
        }

        if (npc->velocity.y == 0.0f) {
            if (npc->local_ai[1] == npc->position.x) {
                npc->local_ai[2] += 1.0f;
                if (npc->local_ai[2] > 10.0f) {
                    npc->direction = 1;
                    npc->velocity.x = (float)npc->direction * num1041;
                    npc->local_ai[2] = 0.0f;
                }
            } else {
                npc->local_ai[2] = 0.0f;
                npc->local_ai[1] = npc->position.x;
            }
        }
    }

    if (npc->ai[2] != 0.0f)
        return TR_TICK_OK;

    npc->no_gravity = 1;
    if (npc->ai[1] == 0.0f) {
        if (npc->collide_y)
            npc->ai[0] = 2.0f;
        if (!npc->collide_y && npc->ai[0] == 2.0f) {
            npc->direction = -npc->direction;
            npc->ai[1] = 1.0f;
            npc->ai[0] = 1.0f;
        }
        if (npc->collide_x) {
            npc->direction_y = -npc->direction_y;
            npc->ai[1] = 1.0f;
        }
    } else {
        if (npc->collide_x)
            npc->ai[0] = 2.0f;
        if (!npc->collide_x && npc->ai[0] == 2.0f) {
            npc->direction_y = -npc->direction_y;
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
        }
        if (npc->collide_y) {
            npc->direction = -npc->direction;
            npc->ai[1] = 0.0f;
        }
    }

    if (!flag53) {
        num1044 = npc->rotation;
        if (npc->direction_y < 0) {
            if (npc->direction < 0) {
                if (npc->collide_x) {
                    npc->rotation = 1.57f;
                    npc->sprite_direction = -1;
                } else if (npc->collide_y) {
                    npc->rotation = 3.14f;
                    npc->sprite_direction = 1;
                }
            } else if (npc->collide_y) {
                npc->rotation = 3.14f;
                npc->sprite_direction = -1;
            } else if (npc->collide_x) {
                npc->rotation = 4.71f;
                npc->sprite_direction = 1;
            }
        } else if (npc->direction < 0) {
            if (npc->collide_y) {
                npc->rotation = 0.0f;
                npc->sprite_direction = -1;
            } else if (npc->collide_x) {
                npc->rotation = 1.57f;
                npc->sprite_direction = 1;
            }
        } else if (npc->collide_x) {
            npc->rotation = 4.71f;
            npc->sprite_direction = -1;
        } else if (npc->collide_y) {
            npc->rotation = 0.0f;
            npc->sprite_direction = 1;
        }

        num1045 = npc->rotation;
        npc->rotation = num1044;
        if ((double)npc->rotation > 6.28)
            npc->rotation -= 6.28f;
        if (npc->rotation < 0.0f)
            npc->rotation += 6.28f;

        num1046 = fabsf(npc->rotation - num1045);
        num1047 = 0.1f;
        if (npc->rotation > num1045) {
            if ((double)num1046 > 3.14) {
                npc->rotation += num1047;
            } else {
                npc->rotation -= num1047;
                if (npc->rotation < num1045)
                    npc->rotation = num1045;
            }
        }
        if (npc->rotation < num1045) {
            if ((double)num1046 > 3.14) {
                npc->rotation -= num1047;
            } else {
                npc->rotation += num1047;
                if (npc->rotation > num1045)
                    npc->rotation = num1045;
            }
        }
    }

    npc->velocity.x = num1041 * (float)npc->direction;
    npc->velocity.y = num1041 * (float)npc->direction_y;
    return TR_TICK_OK;
}
