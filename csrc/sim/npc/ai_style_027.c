/* Exact port of the inline aiStyle 27 body (Wall of Flesh mouth).
 * Oracle: NPC.cs 17557-17902. Census type 113. Unknown types fail closed.
 * FindFrame shares the type 113/114 case at NPC.cs 55820-55836.
 * Eye (114) and Hungry (115) NewNPC on the first tick; leech, expert
 * Hungry, and dead-player despawn stay fail-closed until a fixture
 * reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style27_types[] = {
    113
};

int tr_npc_style27_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style27_types) / sizeof(k_style27_types[0]); i++) {
        if (k_style27_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-77. */
    return npc->position.y + (float)(npc->height / 2);
}

static int32_t count_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.CountNPCS. NPC.cs 58955-58965. */
    int32_t n = 0;
    int32_t i;
    int32_t cap = sim->npc_count;

    if (cap > 200)
        cap = 200;
    for (i = 0; i < 200 && i < cap && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            n++;
    }
    return n;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int tile_has_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    return w->liquid[id].amount > 0;
}

static int in_world_fluff(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.InWorld(x, y, 2). WorldGen.cs InWorld fluff compare. */
    return tr_worldgen_in_world(x, y, 2, sim->world.max_tiles_x,
                                sim->world.max_tiles_y);
}

static int scan_solid_or_liquid(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                int32_t *hits)
{
    int solid;

    /* NPC.cs 17649-17657 / 17692-17700. InWorld && (SolidTile || liquid). */
    if (!in_world_fluff(sim, x, y))
        return TR_TICK_OK;
    if (!tile_in(&sim->ck->world, x, y)) {
        *hits += 15;
        return TR_TICK_OK;
    }
    solid = worldgen_solid_tile(sim, x, y);
    if (solid < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTile type NPC.cs 17651");
    if (solid || tile_has_liquid(&sim->ck->world, x, y))
        *hits += 1;
    return TR_TICK_OK;
}

static int32_t clamp_f32_to_i32(float v, float lo, float hi)
{
    /* (int)MathHelper.Clamp. Microsoft.Xna.Framework.MathHelper. */
    float c = v;
    if (c < lo)
        c = lo;
    if (c > hi)
        c = hi;
    return tr_f32_to_i32(c);
}

static int target_closest_wof(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int face_target)
{
    float distance = 0.0f;
    float real_dist = 0.0f;
    int t = 0;
    int32_t tank_target = -1;
    int32_t j;
    int32_t n;

    /* NPC.TargetClosest_WOF. NPC.cs 59032-59044. Gross players only. */
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (j = 0; j < n && j < 255; j++) {
        tr_tick_player_t *pl = &sim->players[j];
        float num;
        float cx;
        float cy;
        if (!pl->active || pl->dead || pl->ghost || !pl->gross)
            continue;
        cx = pl->position.x + (float)(pl->width / 2);
        cy = pl->position.y + (float)(pl->height / 2);
        num = fabsf(cx - npc->position.x + (float)(npc->width / 2))
            + fabsf(cy - npc->position.y + (float)(npc->height / 2));
        num -= (float)pl->aggro;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            num += 1000.0f;
        if (!t || num < distance) {
            t = 1;
            tank_target = -1;
            real_dist = fabsf(cx - npc->position.x + (float)(npc->width / 2))
                + fabsf(cy - npc->position.y + (float)(npc->height / 2));
            distance = num;
            npc->target = j;
        }
        if (pl->tank_pet >= 0 && !(npc->type >= 0 && npc->type < 688
                                   && pl->npc_type_no_aggro[npc->type])) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tankPet TargetClosest_WOF NPC.cs 59061");
        }
    }
    (void)real_dist;
    if (tank_target >= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented tankTarget TargetClosest_WOF NPC.cs 59072");
    }
    if (npc->target < 0 || npc->target >= 255)
        npc->target = 0;
    {
        tr_tick_player_t *pl;
        int32_t ti = npc->target;
        int face = face_target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        npc->target_rect.x = tr_f32_to_i32(pl->position.x);
        npc->target_rect.y = tr_f32_to_i32(pl->position.y);
        npc->target_rect.w = pl->width;
        npc->target_rect.h = pl->height;
        if (pl->dead)
            face = 0;
        if (npc->type >= 0 && npc->type < 688 && pl->npc_type_no_aggro[npc->type]
            && npc->direction != 0)
            face = 0;
        if (face) {
            int flag = npc->old_target >= 0 && npc->old_target <= 254;
            int num = (pl->item_animation == 0 && pl->aggro < 0) ? 1 : 0;
            int flag2 = npc->boss ? 0 : 1;
            if (!(num && flag && flag2)) {
                npc->direction = 1;
                if ((float)(npc->target_rect.x + npc->target_rect.w / 2)
                    < npc->position.x + (float)(npc->width / 2))
                    npc->direction = -1;
                npc->direction_y = 1;
                if ((float)(npc->target_rect.y + npc->target_rect.h / 2)
                    < npc->position.y + (float)(npc->height / 2))
                    npc->direction_y = -1;
            }
        }
    }
    if (npc->confused)
        npc->direction *= -1;
    if ((npc->direction != npc->old_direction || npc->direction_y != npc->old_direction_y
         || npc->target != npc->old_target)
        && !npc->collide_x && !npc->collide_y)
        npc->net_update = 1;
    return TR_TICK_OK;
}

static int spawn_first_tick(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num368)
{
    float num386;
    float num388;
    float num389;
    int32_t slot;
    int32_t x;
    int32_t i;
    int rc;
    float center_y;

    /* NPC.cs 17891-17901. Two eyes then eleven Hungry. */
    npc->local_ai[0] = 2.0f;
    center_y = npc->position.y + (float)(npc->height / 2);
    num386 = (center_y + (float)sim->world.wof_draw_area_top) / 2.0f;
    x = tr_f32_to_i32(npc->position.x);
    rc = tr_npc_new(sim, x, tr_f32_to_i32(num386), 114, npc->who_am_i,
                    1.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    num388 = (center_y + (float)sim->world.wof_draw_area_bottom) / 2.0f;
    rc = tr_npc_new(sim, x, tr_f32_to_i32(num388), 114, npc->who_am_i,
                    -1.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    num389 = (center_y + (float)sim->world.wof_draw_area_bottom) / 2.0f;
    (void)num368;
    for (i = 0; i < 11; i++) {
        rc = tr_npc_new(sim, x, tr_f32_to_i32(num389), 115, npc->who_am_i,
                        (float)i * 0.1f - 0.05f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_027(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t num359;
    int32_t num360;
    int32_t num361;
    int32_t num362;
    int32_t num363;
    int32_t num364;
    int32_t num365;
    int32_t num366;
    float num368;
    float num369;
    tr_tick_player_t *pl;
    float vector38_x;
    float vector38_y;
    float num374;
    float num375;
    float num376;
    float num377;
    int32_t underworld;
    int32_t max_x;
    int32_t max_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_027 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_027 has no checkpoint");
    if (!tr_npc_style27_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=27 NPC.cs 17557",
                                (int)npc->type);

    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;

    /* NPC.cs 17559-17560. World-edge despawn. */
    if (npc->position.x < 160.0f
        || npc->position.x > (float)((max_x - 10) * 16))
        npc->active = 0;

    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        sim->world.wof_draw_area_bottom = -1;
        sim->world.wof_draw_area_top = -1;
    }

    /* NPC.cs 17568-17594. For-the-worthy Fire Imp spawn while the Wall
     * walks. Main.rand gates before the CountNPCS check (short-circuit). */
    if (sim->world.get_good_world && sim->world.net_mode != 1
        && tr_rng_next_max(&sim->main_rand, 180, 17568u) == 0
        && count_npcs_type(sim, 24) < 4) {
        int32_t num350;
        for (num350 = 0; num350 < 1; num350++) {
            int32_t num352;
            for (num352 = 0; num352 < 1000; num352++) {
                int32_t num353 = tr_f32_to_i32(npc_center_x(npc) / 16.0f);
                int32_t num354 = tr_f32_to_i32(npc_center_y(npc) / 16.0f);
                if (npc->target >= 0) {
                    tr_tick_player_t *tpl = player_at(sim, npc->target);
                    if (tpl) {
                        num353 = tr_f32_to_i32((tpl->position.x
                                                + (float)(tpl->width / 2)) / 16.0f);
                        num354 = tr_f32_to_i32((tpl->position.y
                                                + (float)(tpl->height / 2)) / 16.0f);
                    }
                }

                num353 += tr_rng_next_range(&sim->main_rand, -50, 51, 17580u);
                num354 += tr_rng_next_range(&sim->main_rand, -50, 51, 17581u);
                while (num354 < max_y - 10
                       && !worldgen_solid_tile(sim, num353, num354))
                    num354++;

                num354--;
                if (!worldgen_solid_tile(sim, num353, num354)) {
                    int32_t num355 = -1;
                    int rc2 = tr_npc_new(sim, num353 * 16 + 8, num354 * 16, 24, 0,
                                         0.0f, 0.0f, 0.0f, 0.0f, 255, &num355);
                    if (rc2 != TR_TICK_OK)
                        return rc2;
                    (void)num355; /* netMode 2 has no send in the tick sim. */
                    break;
                }
            }
        }
    }

    npc->ai[1] += 1.0f;
    if (npc->ai[2] == 0.0f) {
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.2)
            npc->ai[1] += 1.0f;
        if (npc->ai[1] > 2700.0f)
            npc->ai[2] = 1.0f;
    }

    if (npc->ai[2] > 0.0f && npc->ai[1] > 60.0f) {
        /* Leech burst. NPC.cs 17608-17622: up to 3 (4 under 30% life)
         * leeches while fewer than 10 are alive. */
        int32_t num357 = 3, k, cnt = 0, slot = -1;

        if ((double)npc->life < (double)npc->life_max * 0.3)
            num357++;
        npc->ai[2] += 1.0f;
        npc->ai[1] = 0.0f;
        if (npc->ai[2] > (float)num357)
            npc->ai[2] = 0.0f;
        for (k = 0; k < 200 && k < sim->npc_count; k++)
            if (sim->npcs[k].active && sim->npcs[k].type == 117)
                cnt++;
        if (sim->world.net_mode != 1 && cnt < 10) {
            int lrc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                 tr_f32_to_i32(npc->position.y + (float)(npc->height / 2) + 20.0f),
                                 117, 1, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);

            if (lrc != TR_TICK_OK)
                return lrc;
            if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP && slot < sim->npc_count)
                sim->npcs[slot].velocity.x = (float)(npc->direction * 8);
        }
    }

    /* NPC.cs 17625-17629. Next(1000) is always drawn; PlaySound is presentation. */
    npc->local_ai[3] += 1.0f;
    if (npc->local_ai[3] >= (float)(600 + tr_rng_next_max(&sim->main_rand, 1000, 17626u))) {
        npc->local_ai[3] = (float)(-tr_rng_next_max(&sim->main_rand, 200, 17628u));
        /* SoundEngine.PlaySound skipped under dedServ. NPC.cs 17628. */
    }

    underworld = max_y - 200;
    num359 = underworld + 10;
    num360 = num359 + 70;
    sim->world.wof_npc_index = npc->who_am_i;
    num361 = tr_f32_to_i32(npc->position.x / 16.0f);
    num362 = tr_f32_to_i32((npc->position.x + (float)npc->width) / 16.0f);
    num363 = tr_f32_to_i32((npc->position.y + (float)(npc->height / 2)) / 16.0f);

    /* Bottom draw-area scan. NPC.cs 17637-17673. */
    num364 = 0;
    num365 = num363 + 7;
    while (num364 < 15 && num365 > underworld) {
        num365++;
        if (num365 > max_y - 10) {
            num365 = max_y - 10;
            break;
        }
        if (num365 < num359)
            continue;
        for (num366 = num361; num366 <= num362; num366++) {
            rc = scan_solid_or_liquid(sim, num366, num365, &num364);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    num365 += 4;
    if (sim->world.wof_draw_area_bottom == -1) {
        sim->world.wof_draw_area_bottom = num365 * 16;
    } else if (sim->world.wof_draw_area_bottom > num365 * 16) {
        sim->world.wof_draw_area_bottom--;
        if (sim->world.wof_draw_area_bottom < num365 * 16)
            sim->world.wof_draw_area_bottom = num365 * 16;
    } else if (sim->world.wof_draw_area_bottom < num365 * 16) {
        sim->world.wof_draw_area_bottom++;
        if (sim->world.wof_draw_area_bottom > num365 * 16)
            sim->world.wof_draw_area_bottom = num365 * 16;
    }

    /* Top draw-area scan. NPC.cs 17675-17716. */
    num364 = 0;
    num365 = num363 - 7;
    while (num364 < 15 && num365 < max_y - 10) {
        num365--;
        if (num365 <= 10) {
            num365 = 10;
            break;
        }
        if (num365 > num360)
            continue;
        if (num365 < num359) {
            num365 = num359;
            break;
        }
        for (num366 = num361; num366 <= num362; num366++) {
            rc = scan_solid_or_liquid(sim, num366, num365, &num364);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    num365 -= 4;
    if (sim->world.wof_draw_area_top == -1) {
        sim->world.wof_draw_area_top = num365 * 16;
    } else if (sim->world.wof_draw_area_top > num365 * 16) {
        sim->world.wof_draw_area_top--;
        if (sim->world.wof_draw_area_top < num365 * 16)
            sim->world.wof_draw_area_top = num365 * 16;
    } else if (sim->world.wof_draw_area_top < num365 * 16) {
        sim->world.wof_draw_area_top++;
        if (sim->world.wof_draw_area_top > num365 * 16)
            sim->world.wof_draw_area_top = num365 * 16;
    }

    sim->world.wof_draw_area_top = clamp_f32_to_i32(
        (float)sim->world.wof_draw_area_top,
        (float)num359 * 16.0f, (float)num360 * 16.0f);
    sim->world.wof_draw_area_bottom = clamp_f32_to_i32(
        (float)sim->world.wof_draw_area_bottom,
        (float)num359 * 16.0f, (float)num360 * 16.0f);
    if (sim->world.wof_draw_area_top > sim->world.wof_draw_area_bottom - 160)
        sim->world.wof_draw_area_top = sim->world.wof_draw_area_bottom - 160;
    else if (sim->world.wof_draw_area_bottom < sim->world.wof_draw_area_top + 160)
        sim->world.wof_draw_area_bottom = sim->world.wof_draw_area_top + 160;

    /* Integer midpoint then float. NPC.cs 17725-17732. */
    num368 = (float)((sim->world.wof_draw_area_bottom + sim->world.wof_draw_area_top) / 2
                     - npc->height / 2);
    if (npc->position.y > num368 + 1.0f)
        npc->velocity.y = -1.0f;
    else if (npc->position.y < num368 - 1.0f)
        npc->velocity.y = 1.0f;
    npc->velocity.y = 0.0f;
    npc->position.y = num368;

    num369 = 1.5f;
    if ((double)npc->life < (double)npc->life_max * 0.75)
        num369 += 0.25f;
    if ((double)npc->life < (double)npc->life_max * 0.5)
        num369 += 0.4f;
    if ((double)npc->life < (double)npc->life_max * 0.25)
        num369 += 0.5f;
    if ((double)npc->life < (double)npc->life_max * 0.1)
        num369 += 0.6f;
    if ((double)npc->life < (double)npc->life_max * 0.66 && expert_mode(sim))
        num369 += 0.3f;
    if ((double)npc->life < (double)npc->life_max * 0.33 && expert_mode(sim))
        num369 += 0.3f;
    if ((double)npc->life < (double)npc->life_max * 0.05 && expert_mode(sim))
        num369 += 0.6f;
    if ((double)npc->life < (double)npc->life_max * 0.035 && expert_mode(sim))
        num369 += 0.6f;
    if ((double)npc->life < (double)npc->life_max * 0.025 && expert_mode(sim))
        num369 += 0.6f;
    if (expert_mode(sim)) {
        num369 *= 1.35f;
        num369 += 0.35f;
    }
    if (sim->world.get_good_world) {
        num369 *= 1.1f;
        num369 += 0.2f;
    }

    if (npc->velocity.x == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (pl && pl->dead) {
            /* NPC.cs 17773-17786. The loop reads Main.player[target] each
             * pass, so it reduces to that one player when active. */
            int32_t num371 = 0;
            if (pl->active) {
                float ncx = npc->position.x + (float)(npc->width / 2);
                float pcx = pl->position.x + (float)(pl->width / 2);
                num371 = (ncx < pcx) ? 1 : -1;
            }
            npc->direction = num371;
        }
        npc->velocity.x = (float)npc->direction;
    }

    if (npc->velocity.x < 0.0f) {
        npc->velocity.x = 0.0f - num369;
        npc->direction = -1;
    } else {
        npc->velocity.x = num369;
        npc->direction = 1;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_027 missing player NPC.cs 17802");
    if (pl->dead || !pl->gross) {
        rc = target_closest_wof(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_027 missing player after WOF NPC.cs 17802");
    }

    if (pl->dead) {
        /* NPC.cs 17805-17815. Sound is presentation. */
        npc->local_ai[1] += 1.0f / 180.0f;
        if (npc->local_ai[1] >= 1.0f) {
            npc->life = 0;
            npc->active = 0;
            return TR_TICK_OK;
        }
    } else {
        /* NPC.cs 17818. Alive: decay the despawn timer. */
        float clamped = npc->local_ai[1] - 1.0f / 30.0f;
        if (clamped < 0.0f)
            clamped = 0.0f;
        if (clamped > 1.0f)
            clamped = 1.0f;
        npc->local_ai[1] = clamped;
    }

    npc->sprite_direction = npc->direction;
    vector38_x = npc->position.x + (float)npc->width * 0.5f;
    vector38_y = npc->position.y + (float)npc->height * 0.5f;
    num374 = pl->position.x + (float)(pl->width / 2) - vector38_x;
    num375 = pl->position.y + (float)(pl->height / 2) - vector38_y;
    num376 = (float)sqrt((double)(num374 * num374 + num375 * num375));
    num377 = num376;
    (void)num377;
    num374 *= num376;
    num375 *= num376;
    if (npc->direction > 0) {
        if (pl->position.x + (float)(pl->width / 2)
            > npc->position.x + (float)(npc->width / 2))
            npc->rotation = (float)atan2((double)(0.0f - num375),
                                         (double)(0.0f - num374))
                + 3.14f;
        else
            npc->rotation = 0.0f;
    } else if (pl->position.x + (float)(pl->width / 2)
               < npc->position.x + (float)(npc->width / 2)) {
        npc->rotation = (float)atan2((double)num375, (double)num374) + 3.14f;
    } else {
        npc->rotation = 0.0f;
    }

    if (expert_mode(sim) && sim->world.net_mode != 1) {
        /* Expert extra Hungry 115. NPC.cs 17842-17887. */
        int32_t num378 = (int32_t)(1.0f + (float)npc->life / (float)npc->life_max * 10.0f);

        num378 *= num378;
        if (num378 < 400)
            num378 = (num378 * 19 + 400) / 20;
        if (num378 < 60)
            num378 = (num378 * 3 + 60) / 4;
        if (num378 < 20)
            num378 = (num378 + 20) / 2;
        num378 = (int32_t)((double)num378 * 0.7);
        if (tr_rng_next_max(&sim->main_rand, num378, 17856u) == 0) {
            float arr[10];
            int32_t num379 = 0, k, max_value;

            for (k = 0; k < 200 && k < sim->npc_count; k++) {
                if (num379 < 10 && sim->npcs[k].active && sim->npcs[k].type == 115)
                    arr[num379++] = sim->npcs[k].ai[0];
            }
            max_value = 1 + num379 * 2;
            if (num379 < 10 && tr_rng_next_max(&sim->main_rand, max_value, 17866u) <= 1) {
                int32_t num381 = -1, it;

                for (it = 0; it < 1000; it++) {
                    int32_t num383 = tr_rng_next_max(&sim->main_rand, 10, 17869u);
                    float num384 = (float)num383 * 0.1f - 0.05f;
                    int ok = 1, q;

                    for (q = 0; q < num379; q++) {
                        if (num384 == arr[q]) {
                            ok = 0;
                            break;
                        }
                    }
                    if (ok) {
                        num381 = num383;
                        break;
                    }
                }
                if (num381 >= 0) {
                    int32_t hslot = -1;

                    rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x), tr_f32_to_i32(num368),
                                    115, npc->who_am_i, (float)num381 * 0.1f - 0.05f, 0.0f, 0.0f,
                                    0.0f, 255, &hslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }

    if (sim->world.net_mode != 1 && npc->local_ai[0] == 1.0f) {
        rc = spawn_first_tick(sim, npc, num368);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style27(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* VanillaFindFrame Wall of Flesh / eye. NPC.cs 55820-55836.
     * dedServ keeps frame height 1. NPC.cs 50535-50547. */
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
    if (!tr_npc_style27_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-27 type NPC.cs 55820");
    }
    if (npc->ai[2] == 0.0f) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 12.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 55829");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
    } else {
        npc->frame.y = 0;
        npc->frame_counter = -60.0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
