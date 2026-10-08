/* Exact port of the inline aiStyle 18 body (jellyfish).
 * Oracle: NPC.cs 16406-16608. Census ai_styles.json style=18. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/light.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style18_types[] = {
    63, 64, 103, 221, 242, 256
};

int tr_npc_style18_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style18_types) / sizeof(k_style18_types[0]); i++) {
        if (k_style18_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state) return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height) return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return (int)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                 >> TR_STATE_SLOPE_SHIFT);
}

static int tile_top_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    /* Tile.topSlope. Tile.cs 342-348. */
    return s == 1 || s == 2;
}

static int tile_left_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    int s = tile_slope(w, x, y);
    /* Tile.leftSlope. Tile.cs 368-374. */
    return s == 2 || s == 4;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y) || !w->liquid) return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int player_can_hit(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static float center_length(const tr_tick_npc_t *npc, const tr_tick_player_t *pl)
{
    float dx;
    float dy;
    float num;
    /* Entity.Center then Vector2.Length. */
    dx = (pl->position.x + (float)pl->width * 0.5f)
        - (npc->position.x + (float)npc->width * 0.5f);
    dy = (pl->position.y + (float)pl->height * 0.5f)
        - (npc->position.y + (float)npc->height * 0.5f);
    num = dx * dx + dy * dy;
    return (float)sqrt((double)num);
}

int tr_npc_ai_style_018(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int flag12;
    const tr_world_t *w;

    if (!sim || !npc || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 18 has no sim");

    type = npc->type;
    w = &sim->ck->world;

    /* NPC.cs 16408-16412. */
    flag12 = 0;
    if (npc->wet && npc->ai[1] == 1.0f)
        flag12 = 1;
    else
        npc->dont_take_damage = 0;

    /* NPC.cs 16414-16441. Classic fixtures skip the expert invuln timer. */
    if (expert_mode(sim) && (type == 63 || type == 64 || type == 103 || type == 242)) {
        if (npc->wet) {
            tr_tick_player_t *pl = player_at(sim, npc->target);
            if (npc->target >= 0 && pl && pl->wet && !pl->dead
                && player_can_hit(sim, npc, pl)
                && center_length(npc, pl) < 150.0f) {
                if (npc->ai[1] == 0.0f)
                    npc->ai[2] += 2.0f;
                else
                    npc->ai[2] -= 0.25f;
            }
            if (flag12) {
                npc->dont_take_damage = 1;
                npc->ai[2] += 1.0f;
                if (npc->ai[2] >= 120.0f)
                    npc->ai[1] = 0.0f;
            } else {
                npc->ai[2] += 1.0f;
                if (npc->ai[2] >= 420.0f) {
                    npc->ai[1] = 1.0f;
                    npc->ai[2] = 0.0f;
                }
            }
        } else {
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
        }
    }

    /* NPC.cs 16441-16452: the jellyfish glow (light only; a no-op outside the
     * client frame). X uses height/2 as the decompiled source does. */
    {
        float num271 = flag12 ? 1.5f : 1.0f;
        rc = TR_TICK_OK;
        int32_t li = tr_f32_to_i32(npc->position.x + (float)(npc->height / 2)) / 16;
        int32_t lj = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
        if (npc->type == 63)
            rc = tr_light_add(sim, li, lj, 0.05f * num271, 0.15f * num271, 0.4f * num271);
        else if (npc->type == 103)
            rc = tr_light_add(sim, li, lj, 0.05f * num271, 0.45f * num271, 0.1f * num271);
        else if (npc->type != 221 && npc->type != 242)
            rc = tr_light_add(sim, li, lj, 0.35f * num271, 0.05f * num271, 0.2f * num271);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->direction == 0) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    if (flag12)
        return TR_TICK_OK;

    if (npc->wet) {
        int32_t num272;
        int32_t num273;
        int flag13;

        /* NPC.cs 16461-16482. (int)Center.X / 16 uses width/2. */
        num272 = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
        num273 = tr_f32_to_i32(npc->position.y + (float)npc->height) / 16;
        if (tile_top_slope(w, num272, num273)) {
            if (tile_left_slope(w, num272, num273)) {
                npc->direction = -1;
                npc->velocity.x = fabsf(npc->velocity.x) * -1.0f;
            } else {
                npc->direction = 1;
                npc->velocity.x = fabsf(npc->velocity.x);
            }
        } else if (tile_top_slope(w, num272, num273 + 1)) {
            if (tile_left_slope(w, num272, num273 + 1)) {
                npc->direction = -1;
                npc->velocity.x = fabsf(npc->velocity.x) * -1.0f;
            } else {
                npc->direction = 1;
                npc->velocity.x = fabsf(npc->velocity.x);
            }
        }

        if (npc->collide_x) {
            npc->velocity.x *= -1.0f;
            npc->direction *= -1;
        }

        if (npc->collide_y) {
            if (npc->velocity.y > 0.0f) {
                npc->velocity.y = fabsf(npc->velocity.y) * -1.0f;
                npc->direction_y = -1;
                npc->ai[0] = -1.0f;
            } else if (npc->velocity.y < 0.0f) {
                npc->velocity.y = fabsf(npc->velocity.y);
                npc->direction_y = 1;
                npc->ai[0] = 1.0f;
            }
        }

        flag13 = 0;
        if (!npc->friendly) {
            tr_tick_player_t *pl;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (pl && pl->wet && !pl->dead && player_can_hit(sim, npc, pl))
                flag13 = 1;
        }

        if (flag13) {
            float num274;
            npc->local_ai[2] = 1.0f;
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x) + 1.57f;
            npc->velocity.x *= 0.98f;
            npc->velocity.y *= 0.98f;
            num274 = 0.2f;
            if (type == 103) {
                npc->velocity.x *= 0.98f;
                npc->velocity.y *= 0.98f;
                num274 = 0.6f;
            }
            if (type == 221) {
                npc->velocity.x *= 0.99f;
                npc->velocity.y *= 0.99f;
                num274 = 1.0f;
            }
            if (type == 242) {
                npc->velocity.x *= 0.995f;
                npc->velocity.y *= 0.995f;
                num274 = 3.0f;
            }
            if (npc->velocity.x > 0.0f - num274 && npc->velocity.x < num274
                && npc->velocity.y > 0.0f - num274 && npc->velocity.y < num274) {
                float num275;
                float num276;
                float num277;
                float num278;
                tr_tick_player_t *pl;
                if (type == 221)
                    npc->local_ai[0] = 1.0f;
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK) return rc;
                num275 = 7.0f;
                if (type == 103)
                    num275 = 9.0f;
                pl = player_at(sim, npc->target);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "aiStyle 18 dash has no target NPC.cs 16539");
                num276 = pl->position.x + (float)(pl->width / 2)
                    - (npc->position.x + (float)npc->width * 0.5f);
                num277 = pl->position.y + (float)(pl->height / 2)
                    - (npc->position.y + (float)npc->height * 0.5f);
                num278 = (float)sqrt((double)(num276 * num276 + num277 * num277));
                num278 = num275 / num278;
                num276 *= num278;
                num277 *= num278;
                npc->velocity.x = num276;
                npc->velocity.y = num277;
            }
            return TR_TICK_OK;
        }

        npc->local_ai[2] = 0.0f;
        npc->velocity.x += (float)npc->direction * 0.02f;
        npc->rotation = npc->velocity.x * 0.4f;
        if (npc->velocity.x < -1.0f || npc->velocity.x > 1.0f)
            npc->velocity.x *= 0.95f;

        if (npc->ai[0] == -1.0f) {
            npc->velocity.y -= 0.01f;
            if (npc->velocity.y < -1.0f)
                npc->ai[0] = 1.0f;
        } else {
            npc->velocity.y += 0.01f;
            if (npc->velocity.y > 1.0f)
                npc->ai[0] = -1.0f;
        }

        {
            /* NPC.cs 16569-16588. Packed tiles are never null. */
            int32_t num279 = tr_f32_to_i32(npc->position.x
                                           + (float)(npc->width / 2)) / 16;
            int32_t num280 = tr_f32_to_i32(npc->position.y
                                           + (float)(npc->height / 2)) / 16;
            if (tile_liquid(w, num279, num280 - 1) > 128) {
                if (tile_active(w, num279, num280 + 1))
                    npc->ai[0] = -1.0f;
                else if (tile_active(w, num279, num280 + 2))
                    npc->ai[0] = -1.0f;
            } else {
                npc->ai[0] = 1.0f;
            }
        }

        if ((double)npc->velocity.y > 1.2 || (double)npc->velocity.y < -1.2)
            npc->velocity.y *= 0.99f;
        return TR_TICK_OK;
    }

    /* Out of water flop. NPC.cs 16596-16607. */
    npc->rotation += npc->velocity.x * 0.1f;
    if (npc->velocity.y == 0.0f) {
        npc->velocity.x *= 0.98f;
        if ((double)npc->velocity.x > -0.01 && (double)npc->velocity.x < 0.01)
            npc->velocity.x = 0.0f;
    }
    npc->velocity.y += 0.2f;
    if (npc->velocity.y > 10.0f)
        npc->velocity.y = 10.0f;
    npc->ai[0] = 1.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style18(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Jellyfish cases: NPC.cs 56144-56207. */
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
    if (type == 63 || type == 64 || type == 103 || type == 242 || type == 256) {
        if ((type == 63 || type == 64 || type == 103 || type == 242)
            && npc->ai[1] == 1.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 6)
                npc->frame.y = num * 4;
            if (npc->frame.y < num * 4)
                npc->frame.y = num * 4;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else {
            npc->frame.y = num * 3;
            if (npc->frame_counter >= 23.0)
                npc->frame_counter = 0.0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 221) {
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56181");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->local_ai[2] == 1.0f) {
            if (npc->local_ai[0] == 1.0f) {
                npc->frame.y = 0;
                npc->local_ai[0] = 0.0f;
            }
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 8.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y >= num * count)
                npc->frame.y = num * count - num;
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 13.0) {
                npc->frame.y += num;
                npc->frame_counter = 0.0;
            }
            if (npc->frame.y >= num * count)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-18 type NPC.cs 56144");
}
