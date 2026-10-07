/* Exact port of the inline aiStyle 8 caster body.
 * Oracle: NPC.cs 13791-14188 plus AI_AttemptToFindTeleportSpot at 12340-12400.
 * Census ai_styles.json style=8.
 * Fixtures reach type 24 (Fire Imp) and type 32 (Dark Caster). Other
 * registered types fail closed at the first unreached branch. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const int32_t k_style8_types[] = {
    24, 29, 32, 45, 172, 281, 282, 283, 284, 285, 286, 533
};

int tr_npc_style8_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style8_types) / sizeof(k_style8_types[0]); i++) {
        if (k_style8_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_008 NPC.cs %d", line);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->wall_type || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

static int tile_lava(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Tile.lava: (bTileHeader & 0x60) == 32. Tile.cs 400. Packed as type 1. */
    if (!tile_in(w, x, y))
        return 0;
    return (w->liquid[tr_tile_id(w, x, y)].flags & 3u) == (uint8_t)TR_LIQUID_LAVA;
}

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs. NPC.cs 73327-73334. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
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

static int dust_slot_6000(tr_tick_sim_t *sim, tr_ck_value_t **out)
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

    /* Dust.NewDust. Dust.cs 145-165. netMode 2, paused, gen, and the
     * screen rectangle return 6000 with no RNG. */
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
                            "unimplemented Dust.NewDust on-screen NPC.cs 13814");
}

static int dust_mutate(tr_ck_value_t *slot, float vx_scale, float vy_scale,
                       int no_gravity, float add_vy)
{
    tr_ck_value_t *f;

    if (!slot)
        return TR_TICK_OK;
    if (no_gravity) {
        f = ck_obj_field(slot, "noGravity");
        if (f && f->kind == TR_CK_KIND_BOOL)
            f->b = 1u;
    }
    f = ck_obj_field(slot, "velocity");
    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x *= vx_scale;
        f->u.vec2.y *= vy_scale;
        f->u.vec2.y += add_vy;
    }
    return TR_TICK_OK;
}

static int dust_loop50(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                       uint32_t scale_site)
{
    int i;
    int rc;
    int32_t idx;
    tr_ck_value_t *slot;

    /* Teleport dust. NPC.cs 13815-13865 and 13876-13926. Types 29/45 draw
     * the scale Next(1, 3) before NewDust, then set noGravity only when the
     * returned dust's scale is above 1; the other args are unused when
     * NewDust is culled. */
    for (i = 0; i < 50; i++) {
        int caster = npc->type == 29 || npc->type == 45;

        if (caster)
            (void)tr_rng_next_range(&sim->main_rand, 1, 3, scale_site);
        rc = dust_new_culled(sim, npc->position.x, npc->position.y, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot_6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (caster) {
            tr_ck_value_t *sc = slot ? ck_obj_field(slot, "scale") : NULL;
            int big = sc && sc->kind == TR_CK_KIND_F32 && sc->u.f32 > 1.0f;

            rc = dust_mutate(slot, 3.0f, 3.0f, big, 0.0f);
        } else {
            rc = dust_mutate(slot, 3.0f, 3.0f, 1, 0.0f);
        }
        if (rc != TR_TICK_OK)
            return rc;
        (void)idx;
    }
    return TR_TICK_OK;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static void rect_union(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                       int32_t bx, int32_t by, int32_t bw, int32_t bh,
                       int32_t *ox, int32_t *oy, int32_t *ow, int32_t *oh)
{
    int32_t x1 = ax < bx ? ax : bx;
    int32_t y1 = ay < by ? ay : by;
    int32_t x2 = (ax + aw) > (bx + bw) ? (ax + aw) : (bx + bw);
    int32_t y2 = (ay + ah) > (by + bh) ? (ay + ah) : (by + bh);
    *ox = x1;
    *oy = y1;
    *ow = x2 - x1;
    *oh = y2 - y1;
}

static int attempt_teleport_spot_ex(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                    int32_t target_tile_x, int32_t target_tile_y,
                                    int32_t range, int32_t telefrag,
                                    float *out_x, float *out_y, int *found)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3 = 0;
    int flag = 0;
    float num4 = 20.0f;
    int32_t fluff = 1;

    /* NPC.AI_AttemptToFindTeleportSpot defaults. NPC.cs 12340-12400. */
    w = &sim->ck->world;
    num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num2 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
    *found = 0;
    *out_x = 0.0f;
    *out_y = 0.0f;
    if (abs(num * 16 - target_tile_x * 16) + abs(num2 * 16 - target_tile_y * 16)
        > 2000) {
        num3 = 100;
        flag = 0;
    }
    while (!flag && num3 < 100) {
        int32_t num5;
        int32_t i;
        int32_t i_end;

        num3++;
        num5 = tr_rng_next_range(&sim->main_rand, target_tile_x - range,
                                 target_tile_x + range + 1, 12354u);
        i = tr_rng_next_range(&sim->main_rand, target_tile_y - range,
                              target_tile_y + range + 1, 12355u);
        i_end = target_tile_y + range;
        for (; i < i_end; i++) {
            int flag2;
            int solid;
            int cq;
            int32_t j;
            int32_t npl;
            int32_t rx;
            int32_t ry;
            int32_t rw;
            int32_t rh;

            if ((i >= num2 - 1 && i <= num2 + 1 && num5 >= num - 1
                 && num5 <= num + 1) || !tile_nactive(w, num5, i))
                continue;
            if (!tile_in(w, num5, i) || !tile_in(w, num5, i - 1))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "teleport tile OOB NPC.cs 12356");

            flag2 = 1;
            {
                int dungeon_caster = (npc->type == 32
                    || (npc->type >= 281 && npc->type <= 286));
                if (dungeon_caster) {
                    uint16_t wall = tile_wall_at(w, num5, i - 1);
                    if (wall >= 348)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "wallDungeon OOB NPC.cs 12360");
                    if (!sim->world.wall_dungeon[wall]) {
                        if (!any_npcs(sim, 35))
                            flag2 = 0;
                    } else if (tile_lava(w, num5, i - 1)) {
                        flag2 = 0;
                    }
                } else if (tile_lava(w, num5, i - 1)) {
                    flag2 = 0;
                }
            }

            {
                uint16_t tt = tile_type_at(w, num5, i);
                if (tt >= 699)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "tileSolid type NPC.cs 12368");
                if (!flag2 || !sim->world.tile_solid[tt])
                    continue;
            }

            {
                tr_collision_query_t cqctx;
                tr_collision_query_init(&cqctx, w);
                cqctx.max_tiles_x = sim->world.max_tiles_x;
                cqctx.max_tiles_y = sim->world.max_tiles_y;
                cq = tr_collision_solid_tiles(&cqctx, num5 - fluff, num5 + fluff,
                                              i - 3 - fluff, i - 1, &solid);
                if (cq != TR_CQ_OK)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "SolidTiles teleport NPC.cs 12372");
                if (solid)
                    continue;
            }

            rx = num5 * 16 - telefrag * 16;
            ry = i * 16 - telefrag * 16;
            rw = 16 + telefrag * 16 * 2;
            rh = 16 + telefrag * 16 * 2;
            npl = sim->player_count;
            if (npl > TR_TICK_SIM_PLAYER_CAP)
                npl = TR_TICK_SIM_PLAYER_CAP;
            for (j = 0; j < npl; j++) {
                const tr_tick_player_t *pl = &sim->players[j];
                int32_t hx;
                int32_t hy;
                int32_t mx;
                int32_t my;
                int32_t ux;
                int32_t uy;
                int32_t uw;
                int32_t uh;

                if (!pl->active || pl->dead || pl->ghost)
                    continue;
                hx = tr_f32_to_i32(pl->position.x);
                hy = tr_f32_to_i32(pl->position.y);
                mx = hx + tr_f32_to_i32(pl->velocity.x * num4);
                my = hy + tr_f32_to_i32(pl->velocity.y * num4);
                rect_union(mx, my, pl->width, pl->height, hx, hy, pl->width,
                           pl->height, &ux, &uy, &uw, &uh);
                if (rect_intersects(rx, ry, rw, rh, ux, uy, uw, uh)) {
                    flag2 = 0;
                    flag = 0;
                    break;
                }
            }
            if (flag2) {
                *out_x = (float)num5;
                *out_y = (float)i;
                flag = 1;
            }
            break;
        }
    }
    *found = flag;
    return TR_TICK_OK;
}

static int attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 float *out_x, float *out_y, int *found)
{
    return attempt_teleport_spot_ex(sim, npc, target_tile_x, target_tile_y, 20, 5,
                                    out_x, out_y, found);
}

/* AI_AttemptToFindTeleportSpot with range / telefrag arguments (fluff 1,
 * not centred, not in air). Chaos Elemental uses (20, 9). */
int tr_npc_attempt_teleport_spot(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 int32_t target_tile_x, int32_t target_tile_y,
                                 int32_t range, int32_t telefrag,
                                 float *out_x, float *out_y, int *found)
{
    return attempt_teleport_spot_ex(sim, npc, target_tile_x, target_tile_y, range,
                                    telefrag, out_x, out_y, found);
}

static int do_cast(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t nx;
    int32_t ny;
    int32_t spawn_type;
    int32_t slot;
    int rc;

    /* NPC.cs 14081-14113. Types 24 and 32 spawn spell NPCs, not projectiles. */
    if (npc->type >= 281 && npc->type <= 286)
        return fail_line(sim, 14034);
    if (npc->type == 172)
        return fail_line(sim, 14095);
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (npc->type == 29 || npc->type == 45 || npc->type == 32) {
        nx = tr_f32_to_i32(npc->position.x) + npc->width / 2;
        ny = tr_f32_to_i32(npc->position.y) - 8;
        /* NPC.cs 14086-14092: Chaos Ball 30, Shadowflame 665, Water Sphere 33. */
        spawn_type = npc->type == 29 ? 30 : npc->type == 45 ? 665 : 33;
    } else {
        nx = tr_f32_to_i32(npc->position.x) + npc->width / 2
            + npc->direction * 8;
        ny = tr_f32_to_i32(npc->position.y) + 20;
        spawn_type = 25;
    }
    rc = tr_npc_new(sim, nx, ny, spawn_type, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    (void)slot;
    return TR_TICK_OK;
}

static int idle_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t idx;
    tr_ck_value_t *slot;

    /* NPC.cs 14119-14185. Sound and lighting are presentation. */
    if (npc->type == 29 || npc->type == 45) {
        /* NPC.cs 14119-14125. */
        if (tr_rng_next_max(&sim->main_rand, 5, 14120u) == 0) {
            tr_ck_value_t *vel;

            rc = dust_new_culled(sim, npc->position.x, npc->position.y + 2.0f,
                                 &idx);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_slot_6000(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_mutate(slot, 0.5f, 1.0f, 1, 0.0f);
            if (rc != TR_TICK_OK)
                return rc;
            vel = slot ? ck_obj_field(slot, "velocity") : NULL;
            if (vel && vel->kind == TR_CK_KIND_VEC2)
                vel->u.vec2.y = -2.0f;
            (void)idx;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 32) {
        if (tr_rng_next_max(&sim->main_rand, 3, 14128u) != 0) {
            rc = dust_new_culled(sim, npc->position.x, npc->position.y + 2.0f,
                                 &idx);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_slot_6000(sim, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = dust_mutate(slot, 0.3f, 0.2f, 1, -1.0f);
            if (rc != TR_TICK_OK)
                return rc;
            (void)idx;
        }
        return TR_TICK_OK;
    }
    if (npc->type == 172)
        return fail_line(sim, 14136);
    if (npc->type == 283 || npc->type == 284)
        return fail_line(sim, 14152);
    if (npc->type == 285 || npc->type == 286)
        return fail_line(sim, 14159);
    if (npc->type == 281 || npc->type == 282)
        return fail_line(sim, 14168);
    if (npc->type == 533)
        return fail_line(sim, 14177);
    if (tr_rng_next_max(&sim->main_rand, 2, 14180u) == 0) {
        rc = dust_new_culled(sim, npc->position.x, npc->position.y + 2.0f, &idx);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_slot_6000(sim, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = dust_mutate(slot, 1.0f, 1.0f, 1, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
        (void)idx;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_008(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    const tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_008 has no sim");
    type = npc->type;
    if (type != 24 && type != 32 && type != 29 && type != 45)
        return fail_line(sim, 13791);

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    npc->velocity.x *= 0.93f;
    if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
        npc->velocity.x = 0.0f;

    if (npc->ai[0] == 0.0f)
        npc->ai[0] = 500.0f;

    if (type == 172)
        return fail_line(sim, 13801);

    if (npc->ai[2] != 0.0f && npc->ai[3] != 0.0f) {
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        rc = dust_loop50(sim, npc, 13817u);
        if (rc != TR_TICK_OK)
            return rc;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        npc->position.x = npc->ai[2] * 16.0f - (float)(npc->width / 2) + 8.0f;
        npc->position.y = npc->ai[3] * 16.0f - (float)npc->height;
        npc->net_offset.x = 0.0f;
        npc->net_offset.y = 0.0f;
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        rc = dust_loop50(sim, npc, 13878u);
        if (rc != TR_TICK_OK)
            return rc;
    }

    npc->ai[0] += 1.0f;
    if (type == 283 || type == 284)
        return fail_line(sim, 13930);
    if (type == 172)
        return fail_line(sim, 13939);
    if (type == 533)
        return fail_line(sim, 13945);
    if (type == 281 || type == 282)
        return fail_line(sim, 13951);
    if (sim->world.get_good_world && type == 24)
        return fail_line(sim, 13961);
    if (npc->ai[0] == 100.0f || npc->ai[0] == 200.0f || npc->ai[0] == 300.0f) {
        npc->ai[1] = 30.0f;
        npc->net_update = 1;
    }

    if ((type == 285 || type == 286) && npc->ai[0] > 400.0f)
        return fail_line(sim, 13973);
    if (type == 533 && npc->ai[0] >= 360.0f)
        return fail_line(sim, 13976);

    if (npc->ai[0] >= 650.0f && sim->world.net_mode != 1) {
        float chosen_x;
        float chosen_y;
        int found;

        npc->ai[0] = 1.0f;
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        rc = attempt_teleport_spot(
            sim, npc,
            tr_f32_to_i32(pl->position.x + (float)(pl->width / 2)) / 16,
            tr_f32_to_i32(pl->position.y + (float)(pl->height / 2)) / 16,
            &chosen_x, &chosen_y, &found);
        if (rc != TR_TICK_OK)
            return rc;
        if (found) {
            npc->ai[1] = 20.0f;
            npc->ai[2] = chosen_x;
            npc->ai[3] = chosen_y;
        }
        npc->net_update = 1;
    }

    if (npc->ai[1] > 0.0f) {
        npc->ai[1] -= 1.0f;
        if (type == 533)
            return fail_line(sim, 13995);
        if (npc->ai[1] == 25.0f) {
            rc = do_cast(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    rc = idle_dust(sim, npc);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

int tr_npc_find_frame_style8(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 24: VanillaFindFrame NPC.cs 58433-58491.
     * Type 32: VanillaFindFrame NPC.cs 58492-58514. */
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
    if (type == 24) {
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        if (npc->ai[1] > 0.0f) {
            if (npc->frame.y < 4)
                npc->frame_counter = 0.0;
            npc->frame_counter += 1.0;
            if (npc->frame_counter <= 4.0)
                npc->frame.y = num * 4;
            else if (npc->frame_counter <= 8.0)
                npc->frame.y = num * 5;
            else if (npc->frame_counter <= 12.0)
                npc->frame.y = num * 6;
            else if (npc->frame_counter <= 16.0)
                npc->frame.y = num * 7;
            else if (npc->frame_counter <= 20.0)
                npc->frame.y = num * 8;
            else {
                npc->frame.y = num * 9;
                npc->frame_counter = 100.0;
            }
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter <= 4.0)
                npc->frame.y = 0;
            else if (npc->frame_counter <= 8.0)
                npc->frame.y = num;
            else if (npc->frame_counter <= 12.0)
                npc->frame.y = num * 2;
            else {
                npc->frame.y = num * 3;
                if (npc->frame_counter >= 16.0)
                    npc->frame_counter = 0.0;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 29 || type == 32 || type == 45) {
        if (npc->velocity.y == 0.0f) {
            if (npc->direction == 1)
                npc->sprite_direction = 1;
            if (npc->direction == -1)
                npc->sprite_direction = -1;
        }
        npc->frame.y = 0;
        if (npc->velocity.y != 0.0f)
            npc->frame.y += num * 2;
        else if (npc->ai[1] > 0.0f)
            npc->frame.y += num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-8 type NPC.cs 58433");
}
