/* Exact port of the inline aiStyle 15 body (King Slime).
 * Oracle: NPC.cs 15674-15979. Census ai_styles.json style=15 type 50.
 * Unknown types fail closed. Teleport, for-the-worthy enrage, despawn,
 * and slime minion spawns stay UNIMPLEMENTED until a fixture reaches them.
 * Dust.NewDust is culled off-screen under netMode 0 (Dust.cs 144-165);
 * callers still write Main.dust[6000]. Gore.NewGore is teleport-only. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style15_types[] = {
    50
};

int tr_npc_style15_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style15_types) / sizeof(k_style15_types[0]); i++) {
        if (k_style15_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_distance(float x1, float y1, float x2, float y2)
{
    float dx = x1 - x2;
    float dy = y1 - y2;
    return (float)sqrt((double)((dx * dx) + (dy * dy)));
}

static void fill_cq(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int can_hit_line_centers(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                                const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;
    float nx;
    float ny;
    float px;
    float py;

    /* Collision.CanHitLine(Center, 0, 0, player.Center, 0, 0). NPC.cs 15790. */
    fill_cq(sim, &cq);
    nx = entity_center_x(npc->position.x, npc->width);
    ny = entity_center_y(npc->position.y, npc->height);
    px = entity_center_x(pl->position.x, pl->width);
    py = entity_center_y(pl->position.y, pl->height);
    return tr_collision_can_hit_line(&cq, nx, ny, 0, 0, px, py, 0, 0);
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

/* Dust.NewDust screen-cull / netMode returns 6000 without RNG. Dust.cs 144-165. */
static int dust_new_culled(tr_tick_sim_t *sim, float pos_x, float pos_y,
                           int32_t *out_index)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos_x);
    vy = tr_f32_to_i32(pos_y);
    if (vx >= rx + rw || rx >= vx + 10 || vy >= ry + rh || ry >= vy + 10) {
        *out_index = 6000;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust on-screen NPC.cs 15932");
}

static int dust_slot6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
{
    tr_ck_value_t *dusts;
    int sec;

    *out = NULL;
    if (!sim->ck)
        return TR_TICK_OK;
    sec = TR_TICK_SEC_COLLECTIONS - TR_TICK_SEC_WORLD_GLOBALS;
    if (sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "collections section");
    dusts = ck_named(&sim->ck->bin_section[sec], "Main.dust");
    if (!dusts)
        return TR_TICK_OK;
    if (dusts->kind != TR_CK_KIND_ARRAY && dusts->kind != TR_CK_KIND_LIST)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust kind");
    if (dusts->n < 6001 || !dusts->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust length");
    *out = &dusts->u.seq.items[6000];
    return TR_TICK_OK;
}

static int style15_slime_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t idx;
    int rc;
    tr_ck_value_t *slot;
    tr_ck_value_t *f;

    /* NPC.cs 15932-15935. NewDust is culled; callers still write
     * Main.dust[6000].noGravity and velocity *= 0.5. */
    rc = dust_new_culled(sim, npc->position.x, npc->position.y, &idx);
    if (rc != TR_TICK_OK)
        return rc;
    rc = dust_slot6000(sim, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot) {
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
        f = ck_obj_field(slot, "velocity");
        if (f && f->kind == TR_CK_KIND_VEC2) {
            f->u.vec2.x *= 0.5f;
            f->u.vec2.y *= 0.5f;
        }
    }
    (void)idx;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style15(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int num2 = 0;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 50. NPC.cs 55722-55748. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type != 50) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-15 type NPC.cs 55722");
    }
    if (npc->ai_action == 0)
        num2 = ((npc->velocity.y < 0.0f) ? 2
                : ((npc->velocity.y > 0.0f) ? 3
                   : ((npc->velocity.x != 0.0f) ? 1 : 0)));
    else if (npc->ai_action == 1)
        num2 = 4;
    if (npc->velocity.y != 0.0f) {
        if (npc->frame.y < num * 4) {
            npc->frame.y = num * 4;
            npc->frame_counter = 0.0;
        }
        if ((npc->frame_counter += 1.0) >= 4.0)
            npc->frame.y = num * 5;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->frame.y >= num * 5) {
        npc->frame.y = num * 4;
        npc->frame_counter = 0.0;
    }
    npc->frame_counter += 1.0;
    if (num2 > 0)
        npc->frame_counter += 1.0;
    if (num2 == 4)
        npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_015(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num236 = 1.0f;
    float num237 = 1.0f;
    int flag6 = 0;
    int flag7 = 0;
    int flag8 = 0;
    int32_t type;
    int32_t ti;
    tr_tick_player_t *pl;
    int rc;
    float npc_cx;
    float npc_cy;
    float pl_cx;
    float pl_cy;
    float dist;
    float top_dy;
    int32_t num256;
    float num255;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_015 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_015 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style15_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=15 NPC.cs 15674",
                                (int)type);

    /* NPC.cs 15682-15685. For-the-worthy scale/speed enrage. */
    if (sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 getGoodWorld enrage NPC.cs 15682");

    npc->ai_action = 0;
    if (npc->ai[3] == 0.0f && npc->life > 0)
        npc->ai[3] = (float)npc->life_max;

    /* NPC.cs 15691-15698. First tick latches localAI[3] and the jump timer. */
    if (npc->local_ai[3] == 0.0f) {
        npc->local_ai[3] = 1.0f;
        flag6 = 1;
        if (sim->world.net_mode != 1) {
            npc->ai[0] = -100.0f;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            npc->net_update = 1;
        }
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 target NPC.cs 15702");

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    pl_cx = entity_center_x(pl->position.x, pl->width);
    pl_cy = entity_center_y(pl->position.y, pl->height);
    dist = vec2_distance(npc_cx, npc_cy, pl_cx, pl_cy);

    /* NPC.cs 15701-15719. Player dead or farther than 3000 px. */
    if (pl->dead || dist > 3000.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 retarget NPC.cs 15703");
        npc_cx = entity_center_x(npc->position.x, npc->width);
        npc_cy = entity_center_y(npc->position.y, npc->height);
        pl_cx = entity_center_x(pl->position.x, pl->width);
        pl_cy = entity_center_y(pl->position.y, pl->height);
        dist = vec2_distance(npc_cx, npc_cy, pl_cx, pl_cy);
        if (pl->dead || dist > 3000.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_015 despawn NPC.cs 15704");
    }

    /* NPC.cs 15722-15787. Grounded teleport search after ai[2] >= 300. */
    if (!pl->dead && npc->time_left > 10 && npc->ai[2] >= 300.0f
        && npc->ai[1] < 5.0f && npc->velocity.y == 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 teleport search NPC.cs 15722");

    /* NPC.cs 15790-15798. Teleport timer: no LOS or height gap > 160. */
    top_dy = npc->position.y - (pl->position.y + (float)pl->height);
    if (top_dy < 0.0f)
        top_dy = -top_dy;
    if (!can_hit_line_centers(sim, npc, pl) || top_dy > 160.0f) {
        npc->ai[2] += 1.0f;
        if (sim->world.net_mode != 1)
            npc->local_ai[0] += 1.0f;
    } else if (sim->world.net_mode != 1) {
        npc->local_ai[0] -= 1.0f;
        if (npc->local_ai[0] < 0.0f)
            npc->local_ai[0] = 0.0f;
    }

    /* NPC.cs 15801-15806. */
    if (npc->time_left < 10 && (npc->ai[0] != 0.0f || npc->ai[1] != 0.0f)) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
        flag7 = 0;
    }

    /* NPC.cs 15809-15867. Teleport vanish (ai[1]==5) and arrive (ai[1]==6). */
    if (npc->ai[1] == 5.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 teleport vanish NPC.cs 15809");
    if (npc->ai[1] == 6.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 teleport arrive NPC.cs 15842");

    npc->dont_take_damage = (uint8_t)(flag8 ? 1 : 0);
    npc->hide = (uint8_t)(flag8 ? 1 : 0);

    if (npc->velocity.y == 0.0f) {
        /* Grounded wait, crouch, and jump. NPC.cs 15870-15917.
         * Jump velocity writes Y then X, matching the oracle float order. */
        npc->velocity.x *= 0.8f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;

        if (!flag7) {
            npc->ai[0] += 2.0f;
            if ((double)npc->life < (double)npc->life_max * 0.8)
                npc->ai[0] += 1.0f;
            if ((double)npc->life < (double)npc->life_max * 0.6)
                npc->ai[0] += 1.0f;
            if ((double)npc->life < (double)npc->life_max * 0.4)
                npc->ai[0] += 2.0f;
            if ((double)npc->life < (double)npc->life_max * 0.2)
                npc->ai[0] += 3.0f;
            if ((double)npc->life < (double)npc->life_max * 0.1)
                npc->ai[0] += 4.0f;

            if (npc->ai[0] >= 0.0f) {
                npc->net_update = 1;
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK) return rc;
                if (npc->ai[1] == 3.0f) {
                    npc->velocity.y = -13.0f;
                    npc->velocity.x += 3.5f * (float)npc->direction;
                    npc->ai[0] = -200.0f;
                    npc->ai[1] = 0.0f;
                } else if (npc->ai[1] == 2.0f) {
                    npc->velocity.y = -6.0f;
                    npc->velocity.x += 4.5f * (float)npc->direction;
                    npc->ai[0] = -120.0f;
                    npc->ai[1] += 1.0f;
                } else {
                    npc->velocity.y = -8.0f;
                    npc->velocity.x += 4.0f * (float)npc->direction;
                    npc->ai[0] = -120.0f;
                    npc->ai[1] += 1.0f;
                }
            } else if (npc->ai[0] >= -30.0f) {
                npc->ai_action = 1;
            }
        }
    } else if (npc->target < 255) {
        /* Airborne horizontal steering. NPC.cs 15919-15929. */
        float num253 = 3.0f;
        if (sim->world.get_good_world)
            num253 = 6.0f;
        if ((npc->direction == 1 && npc->velocity.x < num253)
            || (npc->direction == -1 && npc->velocity.x > 0.0f - num253)) {
            if ((npc->direction == -1 && (double)npc->velocity.x < 0.1)
                || (npc->direction == 1 && (double)npc->velocity.x > -0.1))
                npc->velocity.x += 0.2f * (float)npc->direction;
            else
                npc->velocity.x *= 0.93f;
        }
    }

    rc = style15_slime_dust(sim, npc);
    if (rc != TR_TICK_OK) return rc;

    if (npc->life <= 0)
        return TR_TICK_OK;

    /* NPC.cs 15939-15951. Scale from remaining life, first-tick force. */
    num255 = (float)npc->life / (float)npc->life_max;
    num255 = num255 * 0.5f + 0.75f;
    num255 *= num236;
    num255 *= num237;
    if (num255 != npc->scale || flag6) {
        npc->position.x += (float)(npc->width / 2);
        npc->position.y += (float)npc->height;
        npc->scale = num255;
        npc->width = tr_f32_to_i32(98.0f * npc->scale);
        npc->height = tr_f32_to_i32(92.0f * npc->scale);
        npc->position.x -= (float)(npc->width / 2);
        npc->position.y -= (float)npc->height;
    }

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    /* NPC.cs 15956-15977. 5% life-drop minion burst. */
    num256 = tr_f64_to_i32((double)npc->life_max * 0.05);
    if ((float)(npc->life + num256) < npc->ai[3])
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_015 minion spawn NPC.cs 15956");
    return TR_TICK_OK;
}
