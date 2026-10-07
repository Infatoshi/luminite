/* Exact port of the inline aiStyle 15 body (King Slime).
 * Oracle: NPC.cs 15674-15979. Census ai_styles.json style=15 type 50.
 * Unknown types fail closed. Teleport, for-the-worthy enrage, despawn,
 * and slime minion spawns stay UNIMPLEMENTED until a fixture reaches them.
 * Dust.NewDust is culled off-screen under netMode 0 (Dust.cs 144-165);
 * callers still write Main.dust[6000]. Gore.NewGore is teleport-only. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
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


/* Tile reads for the teleport search (critters lane). */
static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && w->tile_type && w->state && x >= 0 && y >= 0
        && x < w->width && y < w->height;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t b;
    if (!tile_in(w, x, y)) return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    return (b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y)) return 0;
    return tr_worldgen_tile_lava(w, tr_tile_id(w, x, y));
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699) return -1;
    return sim->world.tile_solid[type] != 0;
}

static int main_tile_solid_top(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699) return -1;
    return sim->world.tile_solid_top[type] != 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    return sim->world.override_for_expert_mode || sim->world.get_good_world;
}

/* Player.FindClosest(position, width, height). Player.cs 3342. */
static int32_t closest_player(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t result = 0;
    int32_t i;
    float best = -1.0f;
    float cx = npc->position.x + (float)(npc->width / 2);
    float cy = npc->position.y + (float)(npc->height / 2);
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *q = &sim->players[i];
        float d;
        if (!q->active || q->dead)
            continue;
        d = fabsf(q->position.x + (float)(q->width / 2) - cx)
            + fabsf(q->position.y + (float)(q->height / 2) - cy);
        if (best == -1.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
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
        if (pl->dead || dist > 3000.0f) {
            /* NPC.cs 15704-15717 (critters lane). EncourageDespawn(10). */
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->direction = (pl_cx < npc_cx) ? 1 : -1;
            if (sim->world.net_mode != 1 && npc->ai[1] != 5.0f) {
                npc->net_update = 1;
                npc->ai[2] = 0.0f;
                npc->ai[0] = 0.0f;
                npc->ai[1] = 5.0f;
                npc->local_ai[1] = (float)(sim->world.max_tiles_x * 16);
                npc->local_ai[2] = (float)(sim->world.max_tiles_y * 16);
            }
        }
    }

    /* NPC.cs 15722-15787. Grounded teleport search after ai[2] >= 300. */
    if (!pl->dead && npc->time_left > 10 && npc->ai[2] >= 300.0f
        && npc->ai[1] < 5.0f && npc->velocity.y == 0.0f) {
        /* Teleport target search. NPC.cs 15722-15787 (critters lane). */
        npc->ai[2] = 0.0f;
        npc->ai[0] = 0.0f;
        npc->ai[1] = 5.0f;
        if (sim->world.net_mode != 1) {
            const tr_world_t *w = &sim->ck->world;
            int32_t p3x, p3y, p4x, p4y;
            float vdx, vdy;
            int32_t num243 = 0;
            int flag9 = 0;
            rc = tr_npc_target_closest(sim, npc, 0);
            if (rc != TR_TICK_OK) return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_015 teleport target NPC.cs 15727");
            npc_cx = entity_center_x(npc->position.x, npc->width);
            npc_cy = entity_center_y(npc->position.y, npc->height);
            pl_cx = entity_center_x(pl->position.x, pl->width);
            pl_cy = entity_center_y(pl->position.y, pl->height);
            p3x = tr_f32_to_i32(npc_cx) >> 4;
            p3y = tr_f32_to_i32(npc_cy) >> 4;
            p4x = tr_f32_to_i32(pl_cx) >> 4;
            p4y = tr_f32_to_i32(pl_cy) >> 4;
            vdx = pl_cx - npc_cx;
            vdy = pl_cy - npc_cy;
            if (npc->local_ai[0] >= 360.0f
                || (float)sqrt((double)(vdx * vdx + vdy * vdy)) > 2000.0f) {
                if (npc->local_ai[0] >= 360.0f)
                    npc->local_ai[0] = 360.0f;
                flag9 = 1;
                num243 = 100;
            }
            while (!flag9 && num243 < 100) {
                int32_t num244, num245, num246, num247;
                int flag10;
                num243++;
                num244 = tr_rng_next_range(&sim->main_rand, p4x - 10, p4x + 10 + 1, 15745u);
                num245 = tr_rng_next_range(&sim->main_rand, p4y - 10, p4y + 1, 15746u);
                if (!tile_in(w, num244, num245))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_015 teleport tile out of world NPC.cs 15747");
                if ((num245 >= p4y - 7 && num245 <= p4y + 7 && num244 >= p4x - 7
                     && num244 <= p4x + 7)
                    || (num245 >= p3y && num245 <= p3y && num244 >= p3x && num244 <= p3x)
                    || tile_nactive(w, num244, num245))
                    continue;
                num246 = num245;
                num247 = 0;
                if (tile_nactive(w, num244, num246)
                    && main_tile_solid(sim, (int32_t)tile_type_at(w, num244, num246)) == 1
                    && main_tile_solid_top(sim, (int32_t)tile_type_at(w, num244, num246)) == 0) {
                    num247 = 1;
                } else {
                    for (; num247 < 150 && num246 + num247 < sim->world.max_tiles_y; num247++) {
                        int32_t num248 = num246 + num247;
                        uint16_t tt = tile_type_at(w, num244, num248);
                        if (tile_nactive(w, num244, num248)
                            && main_tile_solid(sim, (int32_t)tt) == 1
                            && main_tile_solid_top(sim, (int32_t)tt) == 0) {
                            num247--;
                            break;
                        }
                    }
                }
                num245 += num247;
                flag10 = 1;
                if (flag10 && tile_lava(w, num244, num245))
                    flag10 = 0;
                if (flag10 && !can_hit_line_centers(sim, npc, pl))
                    flag10 = 0;
                if (flag10) {
                    npc->local_ai[1] = (float)(num244 * 16 + 8);
                    npc->local_ai[2] = (float)(num245 * 16 + 16);
                    flag9 = 1;
                    break;
                }
            }
            if (num243 >= 100) {
                /* Player.FindClosest(position, width, height).Bottom. */
                const tr_tick_player_t *cp = player_at(sim, closest_player(sim, npc));
                if (!cp)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_015 teleport fallback NPC.cs 15783");
                npc->local_ai[1] = cp->position.x + (float)(cp->width / 2);
                npc->local_ai[2] = cp->position.y + (float)cp->height;
            }
        }
    }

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
    if (npc->ai[1] == 5.0f) {
        /* Vanish. NPC.cs 15808-15840 (critters lane). Gore and dust. */
        flag7 = 1;
        npc->ai_action = 1;
        npc->ai[0] += 1.0f;
        num236 = (60.0f - npc->ai[0]) / 60.0f;
        if (num236 < 0.0f) num236 = 0.0f;
        if (num236 > 1.0f) num236 = 1.0f;
        num236 = 0.5f + num236 * 0.5f;
        if (npc->ai[0] >= 60.0f)
            flag8 = 1;
        if (npc->ai[0] == 60.0f) {
            rc = tr_npc_gore_new(sim, entity_center_x(npc->position.x, npc->width) + -40.0f,
                                 entity_center_y(npc->position.y, npc->height)
                                     + (float)(-npc->height / 2),
                                 npc->velocity.x, npc->velocity.y, 734, 1.0f, NULL);
            if (rc != TR_TICK_OK) return rc;
        }
        if (npc->ai[0] >= 60.0f && sim->world.net_mode != 1) {
            /* Bottom = (localAI[1], localAI[2]). */
            npc->position.x = npc->local_ai[1] - (float)(npc->width / 2);
            npc->position.y = npc->local_ai[2] - (float)npc->height;
            npc->ai[1] = 6.0f;
            npc->ai[0] = 0.0f;
            npc->net_update = 1;
        }
        if (!flag8) {
            int k;
            for (k = 0; k < 10; k++) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, npc->position.x + -20.0f, npc->position.y,
                                     npc->width + 40, npc->height, 4, npc->velocity.x,
                                     npc->velocity.y, 150, 78, 136, 255, 80, 2.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    } else if (npc->ai[1] == 6.0f) {
        /* Arrive. NPC.cs 15841-15866 (critters lane). */
        int k;
        flag7 = 1;
        npc->ai_action = 0;
        npc->ai[0] += 1.0f;
        num236 = npc->ai[0] / 30.0f;
        if (num236 < 0.0f) num236 = 0.0f;
        if (num236 > 1.0f) num236 = 1.0f;
        num236 = 0.5f + num236 * 0.5f;
        if (npc->ai[0] >= 30.0f && sim->world.net_mode != 1) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        for (k = 0; k < 10; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x + -20.0f, npc->position.y,
                                 npc->width + 40, npc->height, 4, npc->velocity.x,
                                 npc->velocity.y, 150, 78, 136, 255, 80, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK) return rc;
        }
    }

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
    if ((float)(npc->life + num256) < npc->ai[3]) {
        /* Minion burst. NPC.cs 15959-15977 (critters lane). */
        int32_t num257;
        int32_t k;
        npc->ai[3] = (float)npc->life;
        num257 = tr_rng_next_range(&sim->main_rand, 1, 4, 15960u);
        for (k = 0; k < num257; k++) {
            int32_t x = tr_f32_to_i32(npc->position.x
                + (float)tr_rng_next_max(&sim->main_rand, npc->width - 32, 15962u));
            int32_t y = tr_f32_to_i32(npc->position.y
                + (float)tr_rng_next_max(&sim->main_rand, npc->height - 32, 15963u));
            int32_t num259 = 1;
            int32_t slot = -1;
            tr_tick_npc_t *m;
            if (expert_mode(sim) && tr_rng_next_max(&sim->main_rand, 4, 15965u) == 0)
                num259 = 535;
            rc = tr_npc_new(sim, x, y, num259, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
            if (rc != TR_TICK_OK) return rc;
            if (slot < 0 || slot >= 200 || slot >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_015 minion slot 200 NPC.cs 15968");
            m = &sim->npcs[slot];
            rc = tr_npc_set_defaults_keep_place(sim, m, num259);
            if (rc != TR_TICK_OK) return rc;
            m->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -15, 16, 15970u) * 0.1f;
            m->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -30, 1, 15971u) * 0.1f;
            m->ai[0] = (float)(-1000 * tr_rng_next_max(&sim->main_rand, 3, 15972u));
            m->ai[1] = 0.0f;
        }
    }
    return TR_TICK_OK;
}
