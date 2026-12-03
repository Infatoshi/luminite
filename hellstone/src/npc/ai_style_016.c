/* Exact port of the inline aiStyle 16 swim body.
 * Oracle: NPC.cs 15981-16306. Census ai_styles.json style=16. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style16_types[] = {
    55, 57, 58, 65, 102, 157, 241, 465, 592, 607, 615
};

int tr_npc_style16_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style16_types) / sizeof(k_style16_types[0]); i++) {
        if (k_style16_types[i] == type)
            return 1;
    }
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

/* Per-call scratch, not sim state: written before every read in the same call
 * (docs/mutable-statics.tsv review, npc-combat lane). */
static _Thread_local int ai16_returned;

/* Collision.GetWaterLine Collision.cs 1076-1113. */
static int get_water_line(const tr_world_t *w, int32_t x, int32_t y, float *h)
{
    int32_t k;
    *h = 0.0f;
    for (k = -2; k <= 1; k++)
        if (!tile_in(w, x, y + k))
            return 0;
    if (w->liquid[tid(w, x, y - 2)].amount > 0)
        return 0;
    for (k = -1; k <= 1; k++) {
        uint8_t l = w->liquid[tid(w, x, y + k)].amount;
        if (l > 0) {
            *h = (float)((y + k + 1) * 16);
            *h -= (float)((int32_t)l / 16);
            return 1;
        }
    }
    return 0;
}

static void ai16_rot_clamp(tr_tick_npc_t *npc)
{
    const float pi = 3.14159274f; /* (float)Math.PI */
    npc->rotation = npc->velocity.y * (float)npc->direction * 0.3f;
    if (npc->rotation < pi * -2.0f / 5.0f)
        npc->rotation = pi * -2.0f / 5.0f;
    if (npc->rotation > pi * 2.0f / 5.0f)
        npc->rotation = pi * 2.0f / 5.0f;
}

/* NPC.cs 15986-16087. A ported arm that C# ends with return sets
 * ai16_returned. */
static int ai16_type615(tr_tick_sim_t *sim, tr_tick_npc_t *npc, const tr_world_t *w)
{
    int rc;
    ai16_returned = 0;
    if (npc->ai[2] == 0.0f) {
        int32_t num261 = tr_rng_next_range(&sim->main_rand, 300, 1200, 15989u);
        if ((npc->ai[3] += 1.0f) >= (float)num261) {
            npc->ai[2] = (float)tr_rng_next_range(&sim->main_rand, 1, 3, 15991u);
            if (npc->ai[2] == 1.0f) {
                tr_collision_query_t cq;
                fill_can_hit(sim, &cq);
                if (!tr_collision_can_hit_line(&cq, npc->position.x, npc->position.y, npc->width,
                                               npc->height, npc->position.x,
                                               npc->position.y - 128.0f, npc->width, npc->height))
                    npc->ai[2] = 2.0f;
            }
            if (npc->ai[2] == 2.0f) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK) return rc;
            }
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
    }
    if (npc->ai[2] == 1.0f) {
        ai16_returned = 1;
        if (npc->collide_y || npc->collide_x) {
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        } else if (npc->wet) {
            npc->velocity.y -= 0.4f;
            if (npc->velocity.y < -6.0f)
                npc->velocity.y = -6.0f;
            ai16_rot_clamp(npc);
            if (npc->ai[3] == 1.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
        } else {
            npc->rotation += (float)npc->direction * 0.2f;
            npc->ai[3] = 1.0f;
            npc->velocity.y += 0.3f;
            if (npc->velocity.y > 10.0f)
                npc->velocity.y = 10.0f;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[2] == 2.0f) {
        ai16_returned = 1;
        if (npc->collide_y || npc->collide_x) {
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        } else if (npc->wet) {
            float h;
            npc->velocity.y -= 0.4f;
            if (npc->velocity.y < -6.0f)
                npc->velocity.y = -6.0f;
            ai16_rot_clamp(npc);
            /* Top.ToTileCoordinates (Entity.Top, (int)v >> 4). */
            if (get_water_line(w, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) >> 4,
                               tr_f32_to_i32(npc->position.y) >> 4, &h)) {
                float y2 = h + 0.0f - npc->position.y;
                npc->velocity.y = y2;
                if (npc->velocity.y < -2.0f) npc->velocity.y = -2.0f;
                if (npc->velocity.y > 0.5f) npc->velocity.y = 0.5f;
                npc->rotation = -3.14159274f / 5.0f * (float)npc->direction;
                npc->velocity.x *= 0.95f;
                if (npc->ai[3] == 0.0f)
                    npc->net_update = 1;
                npc->ai[3]++;
                if (npc->ai[3] >= 300.0f) {
                    npc->ai[2] = 0.0f;
                    npc->ai[3] = 0.0f;
                    npc->net_update = 1;
                    npc->velocity.y = 4.0f;
                }
                /* PlaySound(45) is presentation; the Next(2) still draws. */
                if (npc->ai[3] == 60.0f)
                    (void)tr_rng_next_max(&sim->main_rand, 2, 16073u);
            }
        } else {
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
            npc->velocity.y += 0.3f;
            if (npc->velocity.y > 10.0f)
                npc->velocity.y = 10.0f;
        }
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_016(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int flag11;
    const tr_world_t *w;

    if (!sim || !npc || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 16 has no sim");

    type = npc->type;
    w = &sim->ck->world;

    /* NPC.cs 15983-15984. */
    if (npc->direction == 0) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    /* Type 615 jump/surface AI. NPC.cs 15986-16087. */
    if (type == 615) {
        rc = ai16_type615(sim, npc, w);
        if (rc != TR_TICK_OK)
            return rc;
        if (ai16_returned)
            return TR_TICK_OK;
    }

    if (npc->wet) {
        flag11 = 0;
        /* NPC.cs 16091-16095. Types 55/592/607/615 never chase. */
        if (type != 55 && type != 592 && type != 607 && type != 615) {
            tr_tick_player_t *pl;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (pl && pl->wet && !pl->dead) {
                tr_collision_query_t cq;
                fill_can_hit(sim, &cq);
                if (tr_collision_can_hit(&cq,
                                         npc->position.x, npc->position.y,
                                         npc->width, npc->height,
                                         pl->position.x, pl->position.y,
                                         pl->width, pl->height))
                    flag11 = 1;
            }
        }

        {
            /* NPC.cs 16097-16118. (int)Center.X / 16, (int)(position.Y+height)/16. */
            int32_t num262 = tr_f32_to_i32(npc->position.x
                                           + (float)(npc->width / 2)) / 16;
            int32_t num263 = tr_f32_to_i32(npc->position.y
                                           + (float)npc->height) / 16;
            if (tile_top_slope(w, num262, num263)) {
                if (tile_left_slope(w, num262, num263)) {
                    npc->direction = -1;
                    npc->velocity.x = fabsf(npc->velocity.x) * -1.0f;
                } else {
                    npc->direction = 1;
                    npc->velocity.x = fabsf(npc->velocity.x);
                }
            } else if (tile_top_slope(w, num262, num263 + 1)) {
                if (tile_left_slope(w, num262, num263 + 1)) {
                    npc->direction = -1;
                    npc->velocity.x = fabsf(npc->velocity.x) * -1.0f;
                } else {
                    npc->direction = 1;
                    npc->velocity.x = fabsf(npc->velocity.x);
                }
            }
        }

        if (!flag11) {
            /* NPC.cs 16120-16139. */
            if (npc->collide_x) {
                npc->velocity.x *= -1.0f;
                npc->direction *= -1;
                npc->net_update = 1;
            }
            if (npc->collide_y) {
                npc->net_update = 1;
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
        }

        if (npc->type == 102) {
            /* NPC.cs 16142-16143. */
            rc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)
                                             + (float)(npc->direction * (npc->width + 8))) / 16,
                              (int32_t)(npc->position.y + 2.0f) / 16, 0.07f, 0.04f, 0.025f);
            if (rc != TR_TICK_OK)
                return rc;
        }

        if (flag11) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            if (type == 157) {
                /* NPC.cs 16147-16166. */
                if (npc->velocity.x > 0.0f && npc->direction < 0)
                    npc->velocity.x *= 0.95f;
                if (npc->velocity.x < 0.0f && npc->direction > 0)
                    npc->velocity.x *= 0.95f;
                npc->velocity.x += (float)npc->direction * 0.25f;
                npc->velocity.y += (float)npc->direction_y * 0.2f;
                if (npc->velocity.x > 8.0f)
                    npc->velocity.x = 7.0f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -7.0f;
                if (npc->velocity.y > 5.0f)
                    npc->velocity.y = 4.0f;
                if (npc->velocity.y < -5.0f)
                    npc->velocity.y = -4.0f;
            } else if (type == 65 || type == 102) {
                /* NPC.cs 16168-16181. */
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
            } else {
                /* NPC.cs 16183-16196. */
                npc->velocity.x += (float)npc->direction * 0.1f;
                npc->velocity.y += (float)npc->direction_y * 0.1f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x = 3.0f;
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x = -3.0f;
                if (npc->velocity.y > 2.0f)
                    npc->velocity.y = 2.0f;
                if (npc->velocity.y < -2.0f)
                    npc->velocity.y = -2.0f;
            }
        } else {
            if (type == 157) {
                /* NPC.cs 16200-16233. */
                {
                    tr_tick_player_t *pl = player_at(sim, npc->target);
                    if (pl && pl->position.y > npc->position.y)
                        npc->direction_y = 1;
                    else
                        npc->direction_y = -1;
                }
                npc->velocity.x += (float)npc->direction * 0.2f;
                if (npc->velocity.x < -2.0f || npc->velocity.x > 2.0f)
                    npc->velocity.x *= 0.95f;
                if (npc->ai[0] == -1.0f) {
                    float num264 = -0.6f;
                    if (npc->direction_y < 0)
                        num264 = -1.0f;
                    if (npc->direction_y > 0)
                        num264 = -0.2f;
                    npc->velocity.y -= 0.02f;
                    if (npc->velocity.y < num264)
                        npc->ai[0] = 1.0f;
                } else {
                    float num265 = 0.6f;
                    if (npc->direction_y < 0)
                        num265 = 0.2f;
                    if (npc->direction_y > 0)
                        num265 = 1.0f;
                    npc->velocity.y += 0.02f;
                    if (npc->velocity.y > num265)
                        npc->ai[0] = -1.0f;
                }
            } else {
                /* NPC.cs 16236-16253. */
                float num266 = 1.0f;
                npc->velocity.x += (float)npc->direction * 0.1f;
                if (type == 615)
                    num266 = 3.0f;
                if (npc->velocity.x < 0.0f - num266 || npc->velocity.x > num266)
                    npc->velocity.x *= 0.95f;
                if (npc->ai[0] == -1.0f) {
                    npc->velocity.y -= 0.01f;
                    if ((double)npc->velocity.y < -0.3)
                        npc->ai[0] = 1.0f;
                } else {
                    npc->velocity.y += 0.01f;
                    if ((double)npc->velocity.y > 0.3)
                        npc->ai[0] = -1.0f;
                }
            }

            {
                /* NPC.cs 16256-16272. Packed tiles are never null. */
                int32_t num267 = tr_f32_to_i32(npc->position.x
                                               + (float)(npc->width / 2)) / 16;
                int32_t num268 = tr_f32_to_i32(npc->position.y
                                               + (float)(npc->height / 2)) / 16;
                if (tile_liquid(w, num267, num268 - 1) > 128) {
                    if (tile_active(w, num267, num268 + 1))
                        npc->ai[0] = -1.0f;
                    else if (tile_active(w, num267, num268 + 2))
                        npc->ai[0] = -1.0f;
                }
            }

            if (type != 157
                && ((double)npc->velocity.y > 0.4 || (double)npc->velocity.y < -0.4))
                npc->velocity.y *= 0.95f;
        }
    } else {
        /* Out of water flop. NPC.cs 16278-16296. */
        if (npc->velocity.y == 0.0f) {
            if (type == 65) {
                npc->velocity.x *= 0.94f;
                if ((double)npc->velocity.x > -0.2 && (double)npc->velocity.x < 0.2)
                    npc->velocity.x = 0.0f;
            } else if (sim->world.net_mode != 1) {
                npc->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -50, -20,
                                                           16286u) * 0.1f;
                npc->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -20, 20,
                                                           16287u) * 0.1f;
                npc->net_update = 1;
            }
        }
        npc->velocity.y += 0.3f;
        if (npc->velocity.y > 10.0f)
            npc->velocity.y = 10.0f;
        npc->ai[0] = 1.0f;
    }

    /* NPC.cs 16299-16304. */
    npc->rotation = npc->velocity.y * (float)npc->direction * 0.1f;
    if ((double)npc->rotation < -0.2)
        npc->rotation = -0.2f;
    if ((double)npc->rotation > 0.2)
        npc->rotation = 0.2f;
    return TR_TICK_OK;
}
