/* Exact port of the inline aiStyle 66 critter-worm body.
 * Oracle: NPC.cs 24741-24819. Census ai_styles.json style=66 CritterWorm.
 * FindFrame: NPC.cs 54048-54076 (374) and 55296-55388 (357/448/484/606 and
 * 485/486/487). */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style66_types[] = {
    357, 374, 448, 484, 485, 486, 487, 606
};

int tr_npc_style66_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style66_types) / sizeof(k_style66_types[0]); i++) {
        if (k_style66_types[i] == type)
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

static int tile_slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return (int)((w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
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

static float vec2_distance(float ax, float ay, float bx, float by)
{
    float dx = ax - bx;
    float dy = ay - by;
    /* Vector2.Distance. float mul/add then Math.Sqrt. */
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static void find_frame_slope(tr_tick_npc_t *npc, const tr_world_t *w)
{
    int32_t i3;
    int32_t j3;
    int slope;

    /* NPC.cs 55322-55339 and 55369-55386. Framing.GetTileSafely OOB is slope 0. */
    i3 = tr_f32_to_i32(npc_center_x(npc)) / 16;
    j3 = tr_f32_to_i32(npc->position.y) / 16;
    slope = tile_slope_at(w, i3, j3);
    if (slope == 0) {
        j3++;
        slope = tile_slope_at(w, i3, j3);
    }
    if (slope == 1) {
        npc->rotation = 0.785f;
        npc->local_ai[0] = 0.0f;
    } else if (slope == 2) {
        npc->rotation = -0.785f;
        npc->local_ai[0] = 0.0f;
    }
}

int tr_npc_find_frame_style66(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    const tr_world_t *w;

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
    if (!tr_npc_style66_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-66 type NPC.cs 55296");
    }
    w = &sim->ck->world;

    if (type == 374) {
        /* VanillaFindFrame type 374. NPC.cs 54048-54076. */
        npc->local_ai[0] = -2.0f;
        if (npc->velocity.y == 0.0f) {
            npc->rotation = 0.0f;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = 0;
                npc->frame_counter = 0.0;
            } else {
                npc->frame_counter += 1.0;
                if (npc->frame_counter > 6.0) {
                    npc->frame_counter = 0.0;
                    npc->frame.y += num;
                    if (npc->frame.y >= num * 4)
                        npc->frame.y = num;
                }
            }
        } else {
            npc->rotation += (float)npc->direction * 0.1f;
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 3.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y >= num * 4)
                    npc->frame.y = num;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }

    if (type == 485 || type == 486 || type == 487) {
        /* VanillaFindFrame types 485-487. NPC.cs 55343-55388. */
        npc->sprite_direction = npc->direction;
        npc->local_ai[0] = -2.0f;
        if (npc->velocity.y == 0.0f) {
            npc->rotation = 0.0f;
            if (npc->velocity.x == 0.0f) {
                npc->frame.y = num;
                npc->frame_counter = 0.0;
            } else {
                npc->frame_counter += (double)fabsf(npc->velocity.x * 5.0f);
                if (npc->frame_counter > 10.0) {
                    npc->frame_counter = 0.0;
                    npc->frame.y += num;
                    if (npc->frame.y > num * 3)
                        npc->frame.y = 0;
                }
            }
        } else {
            npc->rotation += (float)npc->direction * 0.1f;
            npc->frame.y = num;
        }
        find_frame_slope(npc, w);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }

    /* Types 357, 448, 484, 606. NPC.cs 55296-55341. */
    npc->local_ai[0] = -2.0f;
    if (npc->velocity.y == 0.0f) {
        npc->rotation = 0.0f;
        if (npc->velocity.x == 0.0f) {
            npc->frame.y = num;
            npc->frame_counter = 0.0;
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 12.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
                if (npc->frame.y > num)
                    npc->frame.y = 0;
            }
        }
    } else {
        npc->rotation += (float)npc->direction * 0.1f;
        npc->frame.y = num;
    }
    find_frame_slope(npc, w);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_066(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t n;
    int32_t i;
    int flag52;
    int32_t num1036;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_066 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_066 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style66_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=66 NPC.cs 24742",
                                (int)type);

    /* NPC.cs 24743-24747. */
    if (type == 484) {
        float num1033 = (float)tr_rng_next_range(&sim->main_rand, 90, 111, 24744u) * 0.01f;
        int lrc;
        num1033 *= (sim->world.ess_scale + 0.5f) / 2.0f;
        lrc = tr_light_add(sim, (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f),
                           (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f),
                           0.3f * num1033, 0.1f * num1033, 0.25f * num1033);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    if (npc->velocity.y == 0.0f) {
        if (npc->ai[0] == 1.0f) {
            if (npc->direction == 0) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->collide_x)
                npc->direction *= -1;
            {
                float num1034 = 0.2f;
                if (type == 485)
                    num1034 = 0.25f;
                if (type == 486)
                    num1034 = 0.325f;
                if (type == 487)
                    num1034 = 0.4f;
                npc->velocity.x = num1034 * (float)npc->direction;
                if (type == 374)
                    npc->velocity.x *= 3.0f;
            }
        } else {
            npc->velocity.x = 0.0f;
        }

        if (sim->world.net_mode != 1) {
            npc->local_ai[1] -= 1.0f;
            if (npc->local_ai[1] <= 0.0f) {
                if (npc->ai[0] == 1.0f) {
                    npc->ai[0] = 0.0f;
                    npc->local_ai[1] = (float)tr_rng_next_range(&sim->main_rand, 300, 900,
                                                                24780u);
                } else {
                    npc->ai[0] = 1.0f;
                    npc->local_ai[1] = (float)tr_rng_next_range(&sim->main_rand, 600, 1800,
                                                                24784u);
                }
                npc->net_update = 1;
            }
        }
    } else if (npc->direction == 0) {
        npc->direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
    }

    if (type != 374)
        return TR_TICK_OK;

    /* NPC.cs 24797-24818. */
    npc->sprite_direction = npc->direction;
    flag52 = 0;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < 255; i++) {
        tr_tick_player_t *pl;
        if (i >= n)
            break;
        pl = &sim->players[i];
        if (!pl->active || pl->dead)
            continue;
        if (!(vec2_distance(player_center_x(pl), player_center_y(pl),
                            npc_center_x(npc), npc_center_y(npc)) > 160.0f)) {
            flag52 = 1;
            break;
        }
    }

    num1036 = 90;
    if (flag52 && npc->ai[1] < (float)num1036)
        npc->ai[1] += 1.0f;

    if (npc->ai[1] == (float)num1036 && sim->world.net_mode != 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Transform(375) truffle burrow NPC.cs 24816");
    }
    return TR_TICK_OK;
}
