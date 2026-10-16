/* Exact port of the inline aiStyle 40 body (wall-crawling spiders).
 * Oracle: NPC.cs 20882-21067. Census ai_styles.json style=40.
 * Types: 165 Jungle Creeper (wall), 237 Black Recluse (wall),
 * 238 Wall Creeper (wall), 240 Blood Crawler (wall), 531 Blood Crawler
 * (crimson wall). Fixtures reach 238 and 531. Type 240 is registered
 * but IdleSounds in the UpdateNPC shell stays fail-closed. Expert-mode
 * web spit stays fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static const int32_t k_style40_types[] = {
    165, 237, 238, 240, 531
};

int tr_npc_style40_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style40_types) / sizeof(k_style40_types[0]); i++) {
        if (k_style40_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return &sim->players[0];
    return &sim->players[i];
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    /* WorldGen.InWorld(x, y). WorldGen.cs 5069-5074. fluff defaults to 0. */
    if (!w || !w->tile_type || !w->state || !w->wall_type)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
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

static int style40_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    const tr_tick_player_t *pl;
    int32_t ti;

    /* Collision.CanHit(position, width, height, player.position, ...).
     * NPC.cs 20930. */
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

/* NPC.NPCCanStickToWalls. NPC.cs 42375-42391. */
static int style40_can_stick_to_walls(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    float cx;
    float cy;

    if (!sim || !npc || !sim->ck)
        return 0;
    w = &sim->ck->world;
    cx = npc->position.x + (float)(npc->width / 2);
    cy = npc->position.y + (float)(npc->height / 2);
    num = tr_f32_to_i32(cx) / 16;
    num2 = tr_f32_to_i32(cy) / 16;
    num3 = 0;
    for (i = num - 1; i <= num + 1; i++) {
        for (j = num2 - 1; j <= num2 + 1; j++) {
            size_t id;
            int32_t t;
            int active;
            int solid;
            int platform;
            uint16_t wall;

            /* Framing.GetTileSafely. Framing.cs 411-422. OOB is an empty tile. */
            if (!tile_in_world(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            t = (int32_t)w->tile_type[id];
            active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
            wall = w->wall_type[id];
            if (t < 0 || t >= 699)
                return -1;
            solid = sim->world.tile_solid[t] != 0;
            platform = tr_tile_sets_platforms(t) != 0;
            if ((!active || !solid || platform) && wall > 0) {
                num3++;
                if (num3 > 4)
                    return 1;
            }
        }
    }
    return 0;
}

/* NPC.Transform for the style-40 wall-to-ground pairs. NPC.cs 65472-65545.
 * TransformVisuals has no RNG on these pairs. NPC.cs 65385-65447. */
static int style40_transform(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t new_type)
{
    int32_t extra;
    int value_zero;
    int32_t buff_type[20];
    int32_t buff_time[20];
    uint8_t player_interaction[256];
    float shimmer;
    int32_t old_height;
    int32_t old_type;
    int32_t life;
    int32_t life_max;
    tr_tick_vec2_t velocity;
    float px;
    float py;
    int32_t sprite_direction;
    uint8_t spawned_from_statue;
    int32_t who;
    int32_t given_name;
    int32_t old_direction_y;
    float vanilla_gravity;
    int rc;
    int i;

    /* Transform is a no-op on clients. NPC.cs 65474. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    extra = npc->extra_value;
    value_zero = (npc->value == 0.0f) ? 1 : 0;
    memcpy(buff_type, npc->buff_type, sizeof(buff_type));
    memcpy(buff_time, npc->buff_time, sizeof(buff_time));
    memcpy(player_interaction, npc->player_interaction, sizeof(player_interaction));
    shimmer = npc->shimmer_transparency;
    old_height = npc->height;
    old_type = npc->type;
    life = npc->life;
    life_max = npc->life_max;
    velocity = npc->velocity;
    px = npc->position.x;
    py = npc->position.y + (float)old_height;
    sprite_direction = npc->sprite_direction;
    spawned_from_statue = npc->spawned_from_statue;
    who = npc->who_am_i;
    given_name = npc->given_name;
    old_direction_y = npc->old_direction_y;
    vanilla_gravity = npc->vanilla_gravity;

    rc = tr_npc_set_defaults_keep_place(sim, npc, new_type);
    if (rc != TR_TICK_OK)
        return rc;
    memcpy(npc->player_interaction, player_interaction, sizeof(player_interaction));
    npc->spawned_from_statue = spawned_from_statue;
    npc->sprite_direction = sprite_direction;
    npc->who_am_i = who;
    npc->given_name = given_name;
    npc->old_direction_y = old_direction_y;
    npc->vanilla_gravity = vanilla_gravity;
    npc->position.x = px;
    npc->position.y = py;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->velocity = velocity;
    npc->position.y -= (float)npc->height;
    for (i = 0; i < 20; i++) {
        npc->buff_type[i] = buff_type[i];
        npc->buff_time[i] = buff_time[i];
    }
    if (value_zero)
        npc->value = 0.0f;
    if (npc->life_max == life_max)
        npc->life = life;
    npc->shimmer_transparency = shimmer;
    npc->extra_value = extra;

    /* TransformVisuals. NPC.cs 65385-65447. Spider pairs have no dust/gore. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!((old_type == 165 && new_type == 164)
          || (old_type == 237 && new_type == 236)
          || (old_type == 238 && new_type == 163)
          || (old_type == 240 && new_type == 239)
          || (old_type == 531 && new_type == 530)
          || (old_type == new_type))) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TransformVisuals %d->%d NPC.cs 65385",
                                (int)old_type, (int)new_type);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;

    if (npc->town_npc || (new_type >= 0 && tr_npc_sets_spawns_with_custom_name(new_type))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented GiveTownUniqueDataToNPCsThatNeedIt NPC.cs 65538");
    }
    if (npc->town_npc) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Transform townNPC NPC.cs 65539");
    }
    npc->alt_texture = 0;
    if (sim->world.net_mode == 2)
        npc->net_update = 1;
    return TR_TICK_OK;
}

int tr_npc_ai_style_040(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    const tr_tick_player_t *pl;
    int32_t ti;
    float num621;
    float num622;
    float num623;
    float num624;
    float num625;
    float num627;
    float vx;
    float vy;
    int stick;
    int rc;
    int32_t new_type;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_040 has no sim");

    type = npc->type;
    if (!tr_npc_style40_supported_type(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=40 NPC.cs 20882",
                                (int)type);
    }

    /* NPC.cs 20883-20884. */
    ti = npc->target;
    pl = NULL;
    if (ti >= 0 && ti != 255 && ti < TR_TICK_SIM_PLAYER_CAP)
        pl = &sim->players[ti];
    if (ti < 0 || ti == 255 || !pl || pl->dead) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    num621 = 2.0f;
    num622 = 0.08f;
    if (type == 237) {
        num621 = 3.0f;
        num622 = 0.12f;
    }
    if (type == 531) {
        num621 = 4.0f;
        num622 = 0.16f;
    }

    /* NPC.cs 20898-20906. */
    vx = npc->position.x + (float)npc->width * 0.5f;
    vy = npc->position.y + (float)npc->height * 0.5f;
    pl = player_at(sim, npc->target);
    num623 = pl->position.x + (float)(pl->width / 2);
    num624 = pl->position.y + (float)(pl->height / 2);
    num623 = (float)(tr_f32_to_i32(num623 / 8.0f) * 8);
    num624 = (float)(tr_f32_to_i32(num624 / 8.0f) * 8);
    vx = (float)(tr_f32_to_i32(vx / 8.0f) * 8);
    vy = (float)(tr_f32_to_i32(vy / 8.0f) * 8);
    num623 -= vx;
    num624 -= vy;
    if (npc->confused) {
        num623 *= -2.0f;
        num624 *= -2.0f;
    }

    num625 = (float)sqrt((double)(num623 * num623 + num624 * num624));
    if (num625 == 0.0f) {
        num623 = npc->velocity.x;
        num624 = npc->velocity.y;
    } else {
        num625 = num621 / num625;
        num623 *= num625;
        num624 *= num625;
    }

    if (pl->dead) {
        num623 = (float)npc->direction * num621 / 2.0f;
        num624 = (0.0f - num621) / 2.0f;
    }

    npc->sprite_direction = -1;
    if (!style40_can_hit_player(sim, npc)) {
        /* NPC.cs 20930-20970. Cannot see the player: wander. */
        npc->ai[0] += 1.0f;
        if (npc->ai[0] > 0.0f)
            npc->velocity.y += 0.023f;
        else
            npc->velocity.y -= 0.023f;
        if (npc->ai[0] < -100.0f || npc->ai[0] > 100.0f)
            npc->velocity.x += 0.023f;
        else
            npc->velocity.x -= 0.023f;
        if (npc->ai[0] > 200.0f)
            npc->ai[0] = -200.0f;
        npc->velocity.x += num623 * 0.007f;
        npc->velocity.y += num624 * 0.007f;
        npc->rotation = (float)atan2((double)npc->velocity.y, (double)npc->velocity.x);
        if ((double)npc->velocity.x > 1.5)
            npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.x < -1.5)
            npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.y > 1.5)
            npc->velocity.y *= 0.9f;
        if ((double)npc->velocity.y < -1.5)
            npc->velocity.y *= 0.9f;
        if (npc->velocity.x > 3.0f)
            npc->velocity.x = 3.0f;
        if (npc->velocity.x < -3.0f)
            npc->velocity.x = -3.0f;
        if (npc->velocity.y > 3.0f)
            npc->velocity.y = 3.0f;
        if (npc->velocity.y < -3.0f)
            npc->velocity.y = -3.0f;
    } else {
        /* NPC.cs 20972-20996. Line of sight: steer toward the snapped target. */
        if (npc->velocity.x < num623) {
            npc->velocity.x += num622;
            if (npc->velocity.x < 0.0f && num623 > 0.0f)
                npc->velocity.x += num622;
        } else if (npc->velocity.x > num623) {
            npc->velocity.x -= num622;
            if (npc->velocity.x > 0.0f && num623 < 0.0f)
                npc->velocity.x -= num622;
        }
        if (npc->velocity.y < num624) {
            npc->velocity.y += num622;
            if (npc->velocity.y < 0.0f && num624 > 0.0f)
                npc->velocity.y += num622;
        } else if (npc->velocity.y > num624) {
            npc->velocity.y -= num622;
            if (npc->velocity.y > 0.0f && num624 < 0.0f)
                npc->velocity.y -= num622;
        }
        npc->rotation = (float)atan2((double)num624, (double)num623);
    }

    if (type == 531)
        npc->rotation += 3.1415927f / 2.0f;

    num627 = 0.5f;
    if (npc->collide_x) {
        npc->net_update = 1;
        npc->velocity.x = npc->old_velocity.x * (0.0f - num627);
        if (npc->direction == -1 && npc->velocity.x > 0.0f && npc->velocity.x < 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->direction == 1 && npc->velocity.x < 0.0f && npc->velocity.x > -2.0f)
            npc->velocity.x = -2.0f;
    }
    if (npc->collide_y) {
        npc->net_update = 1;
        npc->velocity.y = npc->old_velocity.y * (0.0f - num627);
        if (npc->velocity.y > 0.0f && (double)npc->velocity.y < 1.5)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < 0.0f && (double)npc->velocity.y > -1.5)
            npc->velocity.y = -2.0f;
    }

    if (((npc->velocity.x > 0.0f && npc->old_velocity.x < 0.0f)
         || (npc->velocity.x < 0.0f && npc->old_velocity.x > 0.0f)
         || (npc->velocity.y > 0.0f && npc->old_velocity.y < 0.0f)
         || (npc->velocity.y < 0.0f && npc->old_velocity.y > 0.0f))
        && !npc->just_hit)
        npc->net_update = 1;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    /* NPC.cs 21028-21044. Expert web spit 472 (damage
     * GetAttackDamage_ForProjectiles(18, 18) = 18) at a visible target. */
    if (sim->world.net_mode != 1 && expert_mode(sim) && npc->target >= 0
        && npc->target < TR_TICK_SIM_PLAYER_CAP
        && (type == 163 || type == 238 || type == 236 || type == 237)) {
        const tr_tick_player_t *tp = &sim->players[npc->target];
        tr_collision_query_t wcq;
        float ncx = npc->position.x + (float)(npc->width / 2);
        float ncy = npc->position.y + (float)(npc->height / 2);
        float pcx = tp->position.x + (float)(tp->width / 2);
        float pcy = tp->position.y + (float)(tp->height / 2);

        fill_can_hit(sim, &wcq);
        if (tr_collision_can_hit(&wcq, ncx, ncy, 1, 1, pcx, pcy, 1, 1)) {
            npc->local_ai[0] += 1.0f;
            if (npc->just_hit) {
                npc->local_ai[0] -= (float)tr_rng_next_range(&sim->main_rand, 20, 60, 21031u);
                if (npc->local_ai[0] < 0.0f)
                    npc->local_ai[0] = 0.0f;
            }
            if (npc->local_ai[0] > (float)tr_rng_next_range(&sim->main_rand, 180, 900, 21036u)) {
                float wvx = pcx - ncx, wvy = pcy - ncy;
                float inv = 1.0f / (float)sqrt((double)(wvx * wvx + wvy * wvy));
                int32_t slot = -1;
                int wrc;

                npc->local_ai[0] = 0.0f;
                wvx *= inv;
                wvy *= inv;
                wvx *= 8.0f;
                wvy *= 8.0f;
                wrc = tr_projectile_new(sim, ncx, ncy, wvx, wvy, 472, 18, 0.0f,
                                        sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (wrc == TR_TICK_OK)
                    wrc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (wrc != TR_TICK_OK)
                    return wrc;
            }
        }
    }

    stick = style40_can_stick_to_walls(sim, npc);
    if (stick < 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCCanStickToWalls tileSolid OOB NPC.cs 42383");
    }
    if (!stick) {
        new_type = type;
        switch (type) {
        case 165:
            new_type = 164;
            break;
        case 237:
            new_type = 236;
            break;
        case 238:
            new_type = 163;
            break;
        case 240:
            new_type = 239;
            break;
        case 531:
            new_type = 530;
            break;
        default:
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_040 Transform type=%d NPC.cs 21048",
                                    (int)type);
        }
        rc = style40_transform(sim, npc, new_type);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style40(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    float num217;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Wall-crawler cases. NPC.cs 55545-55566. */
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
    switch (type) {
    case 165:
    case 237:
    case 238:
    case 240:
    case 531:
        num217 = 0.5f;
        if (type == 531)
            num217 = 0.4f;
        npc->frame_counter += (double)((fabsf(npc->velocity.x) + fabsf(npc->velocity.y))
                                       * num217);
        if (npc->frame_counter < 6.0)
            npc->frame.y = 0;
        else if (npc->frame_counter < 12.0)
            npc->frame.y = num;
        else if (npc->frame_counter < 18.0)
            npc->frame.y = num * 2;
        else if (npc->frame_counter < 24.0)
            npc->frame.y = num * 3;
        else
            npc->frame_counter = 0.0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-40 type NPC.cs 55545");
    }
}
