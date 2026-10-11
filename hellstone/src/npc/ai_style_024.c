/* Exact port of the inline aiStyle 24 bird body.
 * Oracle: NPC.cs 17322-17477. Census ai_styles.json style=24. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style24_types[] = {
    74, 297, 298, 442, 611, 671, 672, 673, 674, 675
};

int tr_npc_style24_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style24_types) / sizeof(k_style24_types[0]); i++) {
        if (k_style24_types[i] == type)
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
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

static int style24_type_611(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num341;
    int32_t n;
    int rc;

    /* NPC.cs 17324-17348. */
    if (npc->local_ai[0] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        npc->ai[0] = 1.0f;
        npc->local_ai[0] = 1.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[0] != 1.0f || sim->world.cloud_alpha != 0.0f || sim->world.day_time)
        return TR_TICK_OK;

    n = sim->npc_count;
    if (n > 200) n = 200;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (num341 = 0; num341 < 200; num341++) {
        tr_tick_npc_t *other;
        if (num341 == npc->who_am_i)
            continue;
        if (num341 >= n)
            continue;
        other = &sim->npcs[num341];
        if (!other->active)
            continue;
        if (other->town_npc) {
            if (fabsf(npc_center_x(npc) - npc_center_x(other)) < 96.0f) {
                float num342 = npc_center_y(other) - npc_center_y(npc);
                if (num342 > 32.0f && num342 < 320.0f) {
                    /* NPC.cs 17339: !Collision.CanHit(this, Main.npc[num341])
                     * -> ai[0] = 2f. CanHit(Entity, Entity) (Collision.cs 313)
                     * is the raw rect overload. */
                    tr_collision_query_t cq;

                    tr_collision_query_init(&cq, &sim->ck->world);
                    cq.max_tiles_x = sim->world.max_tiles_x;
                    cq.max_tiles_y = sim->world.max_tiles_y;
                    cq.tile_solid = sim->world.tile_solid;
                    cq.tile_solid_len = 699;
                    cq.tile_solid_top = sim->world.tile_solid_top;
                    cq.tile_solid_top_len = 699;
                    if (!tr_collision_can_hit(&cq, npc->position.x, npc->position.y,
                                              npc->width, npc->height,
                                              other->position.x, other->position.y,
                                              other->width, other->height))
                        npc->ai[0] = 2.0f;
                }
            }
        } else if (other->type == npc->type && other->ai[0] != 1.0f
                   && fabsf(npc_center_x(npc) - npc_center_x(other)) < 320.0f) {
            npc->ai[0] = 1.0f;
            break;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_024(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_024 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_024 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style24_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=24 NPC.cs 17322",
                                (int)type);

    /* NPC.cs 17323. */
    npc->no_gravity = 1;
    if (type == 611) {
        rc = style24_type_611(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 17351-17372. */
        npc->no_gravity = 0;
        if (type == 611 && (sim->world.cloud_alpha > 0.0f || sim->world.day_time))
            npc->ai[0] = 1.0f;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        if (sim->world.net_mode != 1) {
            if (npc->release_owner != 255 || npc->velocity.x != 0.0f
                || npc->velocity.y < 0.0f || (double)npc->velocity.y > 0.3) {
                npc->ai[0] = 1.0f;
                npc->net_update = 1;
                npc->direction = -npc->direction;
            } else if (type != 611) {
                int32_t px, py, pw, ph;
                int32_t rx, ry, rw, rh;
                ti = npc->target;
                pl = player_at(sim, ti);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_024 target NPC.cs 17364");
                px = tr_f32_to_i32(pl->position.x);
                py = tr_f32_to_i32(pl->position.y);
                pw = pl->width;
                ph = pl->height;
                rx = tr_f32_to_i32(npc->position.x) - 100;
                ry = tr_f32_to_i32(npc->position.y) - 100;
                rw = npc->width + 200;
                rh = npc->height + 200;
                if (rect_intersects(rx, ry, rw, rh, px, py, pw, ph)
                    || npc->life < npc->life_max) {
                    npc->ai[0] = 1.0f;
                    npc->velocity.y -= 6.0f;
                    npc->net_update = 1;
                    npc->direction = -npc->direction;
                }
            }
        }
    } else if (npc->ai[0] == 2.0f) {
        /* NPC.cs 17374-17384. Owl landing. */
        npc->velocity.x *= 0.98f;
        if (npc->velocity.y == 0.0f) {
            npc->ai[0] = 0.0f;
            npc->velocity.x = 0.0f;
        }
        npc->velocity.y += 0.05f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
    } else {
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_024 fly target NPC.cs 17385");
        if (!pl->dead) {
            float num343 = 3.0f;
            int32_t num344;
            int32_t num345;
            int flag23 = 1;
            int32_t num346 = 15;
            int flag24 = 0;
            int32_t num347;
            const tr_world_t *w;

            /* NPC.cs 17386-17463. */
            if (type == 671 || type == 672 || type == 673 || type == 674 || type == 675)
                num343 = 4.0f;

            if (npc->collide_x) {
                npc->direction *= -1;
                npc->velocity.x = npc->old_velocity.x * -0.5f;
                if (npc->direction == -1 && npc->velocity.x > 0.0f
                    && npc->velocity.x < num343 - 1.0f)
                    npc->velocity.x = num343 - 1.0f;
                if (npc->direction == 1 && npc->velocity.x < 0.0f
                    && npc->velocity.x > 0.0f - num343 + 1.0f)
                    npc->velocity.x = 0.0f - num343 + 1.0f;
            }

            if (npc->collide_y) {
                npc->velocity.y = npc->old_velocity.y * -0.5f;
                if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
                    npc->velocity.y = 1.0f;
                if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
                    npc->velocity.y = -1.0f;
            }

            if (npc->direction == -1 && npc->velocity.x > 0.0f - num343) {
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > num343)
                    npc->velocity.x -= 0.1f;
                else if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= 0.05f;
                if (npc->velocity.x < 0.0f - num343)
                    npc->velocity.x = 0.0f - num343;
            } else if (npc->direction == 1 && npc->velocity.x < num343) {
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < 0.0f - num343)
                    npc->velocity.x += 0.1f;
                else if (npc->velocity.x < 0.0f)
                    npc->velocity.x += 0.05f;
                if (npc->velocity.x > num343)
                    npc->velocity.x = num343;
            }

            num344 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
                + npc->direction;
            num345 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
            w = &sim->ck->world;
            for (num347 = num345; num347 < num345 + num346; num347++) {
                int sol;
                if (!tr_worldgen_in_world(num344, num347, 0, sim->world.max_tiles_x,
                                          sim->world.max_tiles_y))
                    continue;
                /* Packed tiles are never null. Empty is nactive=0, liquid=0. */
                sol = 0;
                if (tile_nactive(w, num344, num347)) {
                    sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num344, num347));
                    if (sol < 0)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented tileSolid OOB NPC.cs 17442");
                }
                if (sol || tile_liquid(w, num344, num347) > 0) {
                    if (num347 < num345 + 5)
                        flag24 = 1;
                    flag23 = 0;
                    break;
                }
            }

            if (flag23)
                npc->velocity.y += 0.05f;
            else
                npc->velocity.y -= 0.1f;
            if (flag24)
                npc->velocity.y -= 0.2f;
            if (npc->velocity.y > 2.0f)
                npc->velocity.y = 2.0f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
        }
    }

    if (npc->wet) {
        /* NPC.cs 17466-17476. */
        npc->ai[1] = 0.0f;
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}
