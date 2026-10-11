/* Exact port of the inline aiStyle 68 duck body.
 * Oracle: NPC.cs 25046-25244. Census ai_styles.json style=68. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"

static const int32_t k_style68_types[] = {
    363, 365, 603, 609
};

int tr_npc_style68_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style68_types) / sizeof(k_style68_types[0]); i++) {
        if (k_style68_types[i] == type)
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

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    int solid;
    int solid_top;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)tile_type_at(w, x, y);
    solid = main_tile_solid(sim, type);
    if (solid < 0)
        return -1;
    if (!solid)
        return 0;
    solid_top = main_tile_solid_top(sim, type);
    if (solid_top < 0)
        return -1;
    if (solid_top)
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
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

static int style68_swim(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 25057-25114. */
    const tr_world_t *w = &sim->ck->world;
    int32_t look_x;
    int32_t look_y;
    int32_t j4;
    int32_t feet_y;
    int32_t cx;
    int32_t cy;
    int st0;
    int st1;
    int st2;
    float num1050;
    float num1054;

    look_x = tr_f32_to_i32(npc_center_x(npc)
                           + (float)((npc->width / 2 + 8) * npc->direction)) / 16;
    look_y = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    if (!tr_worldgen_in_world(look_x, look_y, 5, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return TR_TICK_OK;

    num1050 = 2.0f;
    npc->velocity.x = (npc->velocity.x * 19.0f + num1050 * (float)npc->direction)
        / 20.0f;
    j4 = tr_f32_to_i32(npc->position.y / 16.0f);
    feet_y = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    st0 = worldgen_solid_tile(sim, look_x, look_y);
    if (st0 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTile OOB NPC.cs 25070");
    st1 = worldgen_solid_tile(sim, look_x, j4);
    if (st1 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTile OOB NPC.cs 25070");
    st2 = worldgen_solid_tile(sim, look_x, feet_y);
    if (st2 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTile OOB NPC.cs 25070");
    if (look_x < 5 || look_x > sim->world.max_tiles_x - 5
        || st0 || st1 || st2 || tile_liquid(w, look_x, feet_y) == 0)
        npc->direction *= -1;
    npc->sprite_direction = npc->direction;
    if (npc->velocity.y > 0.0f)
        npc->velocity.y *= 0.5f;
    npc->no_gravity = 1;

    cx = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
    cy = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
    num1054 = npc->position.y + (float)npc->height;
    if (tile_liquid(w, cx, cy - 1) > 0) {
        num1054 = (float)(cy * 16);
        num1054 -= (float)((int)tile_liquid(w, cx, cy - 1) / 16);
    } else if (tile_liquid(w, cx, cy) > 0) {
        num1054 = (float)((cy + 1) * 16);
        num1054 -= (float)((int)tile_liquid(w, cx, cy) / 16);
    } else if (tile_liquid(w, cx, cy + 1) > 0) {
        num1054 = (float)((cy + 2) * 16);
        num1054 -= (float)((int)tile_liquid(w, cx, cy + 1) / 16);
    }
    num1054 -= 6.0f;
    if (npc_center_y(npc) > num1054) {
        npc->velocity.y -= 0.1f;
        if (npc->velocity.y < -8.0f)
            npc->velocity.y = -8.0f;
        if (npc_center_y(npc) + npc->velocity.y < num1054)
            npc->velocity.y = num1054 - npc_center_y(npc);
    } else {
        npc->velocity.y = num1054 - npc_center_y(npc);
    }
    return TR_TICK_OK;
}

static int style68_ground(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 25049-25133. */
    int32_t num1048;
    int32_t num1049;
    int rc;
    tr_tick_player_t *pl;
    int32_t px;
    int32_t py;
    int32_t pw;
    int32_t ph;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;

    npc->no_gravity = 0;
    num1048 = npc->direction;
    num1049 = npc->target;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK) return rc;
    if (num1049 >= 0 && num1048 != 0)
        npc->direction = num1048;

    if (npc->wet) {
        rc = style68_swim(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    if (!npc->wet) {
        npc->ai[0] = 1.0f;
        npc->net_update = 1;
        npc->direction = -npc->direction;
        return TR_TICK_OK;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_068 target NPC.cs 25127");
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
    return TR_TICK_OK;
}

static int style68_fly(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 25135-25243. */
    tr_tick_player_t *pl;
    int flag54;
    int flag55;
    int flag56;
    int32_t num1056;
    int32_t num1057;
    int32_t num1058;
    int32_t num1059;
    const tr_world_t *w;

    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_068 fly target NPC.cs 25136");
    if (pl->dead)
        return TR_TICK_OK;

    flag54 = 0;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= 300.0f)
        flag54 = 1;

    if (flag54) {
        if (npc->velocity.y == 0.0f || npc->collide_y || npc->wet) {
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
            if (sim->world.net_mode != 1) {
                if ((npc->type == 363 || npc->type == 365
                     || npc->type == 603 || npc->type == 609) && !npc->wet) {
                    /* A flying bird lands: Transform(type - 1). NPC.cs 25151-25157. */
                    int32_t dir = npc->direction;
                    int trc = tr_npc_transform(sim, npc, npc->type - 1);
                    if (trc == TR_TICK_OK)
                        trc = tr_npc_target_closest(sim, npc, 1);
                    if (trc != TR_TICK_OK)
                        return trc;
                    npc->direction = dir;
                    npc->ai[0] = 0.0f;
                    npc->ai[1] = (float)(200 + tr_rng_next_max(&sim->main_rand, 200, 25157u));
                }
                npc->net_update = 1;
            }
        } else {
            npc->velocity.x *= 0.98f;
            npc->velocity.y += 0.1f;
            if (npc->velocity.y > 2.0f)
                npc->velocity.y = 2.0f;
        }
        return TR_TICK_OK;
    }

    if (npc->collide_x) {
        npc->direction *= -1;
        npc->velocity.x = npc->old_velocity.x * -0.5f;
        if (npc->direction == -1 && npc->velocity.x > 0.0f && npc->velocity.x < 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->direction == 1 && npc->velocity.x < 0.0f && npc->velocity.x > -2.0f)
            npc->velocity.x = -2.0f;
    }

    if (npc->collide_y) {
        npc->velocity.y = npc->old_velocity.y * -0.5f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
            npc->velocity.y = 1.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
            npc->velocity.y = -1.0f;
    }

    if (npc->direction == -1 && npc->velocity.x > -3.0f) {
        npc->velocity.x -= 0.1f;
        if (npc->velocity.x > 3.0f)
            npc->velocity.x -= 0.1f;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x -= 0.05f;
        if (npc->velocity.x < -3.0f)
            npc->velocity.x = -3.0f;
    } else if (npc->direction == 1 && npc->velocity.x < 3.0f) {
        npc->velocity.x += 0.1f;
        if (npc->velocity.x < -3.0f)
            npc->velocity.x += 0.1f;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x += 0.05f;
        if (npc->velocity.x > 3.0f)
            npc->velocity.x = 3.0f;
    }

    num1056 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction;
    num1057 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    flag55 = 1;
    num1058 = 15;
    flag56 = 0;
    w = &sim->ck->world;
    for (num1059 = num1057; num1059 < num1057 + num1058; num1059++) {
        int sol;
        /* Packed tiles are never null. Empty is nactive=0, liquid=0.
         * C# IndexOutOfRange on OOB; stay fail-closed. */
        if (!tile_in(w, num1056, num1059))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tile OOB NPC.cs 25219");
        sol = 0;
        if (tile_nactive(w, num1056, num1059)) {
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num1056, num1059));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid OOB NPC.cs 25222");
        }
        if (sol || tile_liquid(w, num1056, num1059) > 0) {
            if (num1059 < num1057 + 5)
                flag56 = 1;
            flag55 = 0;
            break;
        }
    }

    if (flag55)
        npc->velocity.y += 0.1f;
    else
        npc->velocity.y -= 0.1f;
    if (flag56)
        npc->velocity.y -= 0.2f;
    if (npc->velocity.y > 3.0f)
        npc->velocity.y = 3.0f;
    if (npc->velocity.y < -4.0f)
        npc->velocity.y = -4.0f;
    return TR_TICK_OK;
}

int tr_npc_ai_style_068(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_068 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_068 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style68_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=68 NPC.cs 25046",
                                (int)type);

    /* NPC.cs 25048. */
    npc->no_gravity = 1;
    if (npc->ai[0] == 0.0f)
        return style68_ground(sim, npc);
    return style68_fly(sim, npc);
}

int tr_npc_find_frame_style68(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame ducks. NPC.cs 56026-56118. */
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
    if (type != 363 && type != 365 && type != 603 && type != 609) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-68 type NPC.cs 56026");
    }

    npc->sprite_direction = npc->direction;
    if (npc->wet) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 8.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y > num * 2)
            npc->frame.y = num;
        if (npc->frame.y < num)
            npc->frame.y = num;
        npc->rotation = 0.0f;
    } else if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        npc->frame.y = num;
        npc->frame_counter = 0.0;
        npc->rotation = 0.0f;
    } else {
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56058");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = num * 11;
        if (npc->frame.y < num * 11)
            npc->frame.y = num * 11;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
