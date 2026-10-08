/* Exact port of NPC.AI_112_FairyCritter.
 * Oracle: NPC.cs 32004-32006 / 35917-36383. Census ai_styles.json style=112.
 * Types 583, 584, 585. Fixtures cover idle hover (ai[2]==0) and flee
 * (ai[2]==1). Lead/treasure/despawn cases stay fail-closed. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>
#include <string.h>

static const int32_t k_style112_types[] = {
    583, 584, 585
};

int tr_npc_style112_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style112_types) / sizeof(k_style112_types[0]); i++) {
        if (k_style112_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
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

static int math_sign_f32(float x)
{
    /* System.Math.Sign(float). */
    if (x > 0.0f)
        return 1;
    if (x < 0.0f)
        return -1;
    return 0;
}

static float math_helper_lerp(float a, float b, float t)
{
    /* Microsoft.Xna.Framework.MathHelper.Lerp. */
    return a + (b - a) * t;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}




static int case0_hover(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    float dx;
    float dy;
    float sx;
    float sy;
    int32_t ti;

    /* NPC.cs 35936-35971. */
    npc->lava_immune = 0;
    npc->no_tile_collide = 0;
    if (npc->ai[0] == 0.0f && npc->ai[1] == 0.0f) {
        npc->ai[0] = npc_center_x(npc);
        npc->ai[1] = npc_center_y(npc);
    }

    if (npc->local_ai[0] == 0.0f) {
        /* NextFloat, Next(2), NextFloat, Next(2). NPC.cs 35946. */
        sx = math_helper_lerp(2.0f, 4.0f, rng_next_float(sim, 35946u))
            * (float)(tr_rng_next_max(&sim->main_rand, 2, 35946u) * 2 - 1);
        sy = math_helper_lerp(1.0f, 2.0f, rng_next_float(sim, 35946u))
            * (float)(tr_rng_next_max(&sim->main_rand, 2, 35946u) * 2 - 1);
        npc->velocity.x = sx * 0.7f;
        npc->velocity.y = sy * 0.7f;
        npc->local_ai[0] = 1.0f;
        npc->net_update = 1;
    }

    dx = npc->ai[0] - npc_center_x(npc);
    dy = npc->ai[1] - npc_center_y(npc);
    if (vec2_len(dx, dy) > 20.0f) {
        float vx = (dx > 0.0f) ? 1.0f : -1.0f;
        float vy = (dy > 0.0f) ? 1.0f : -1.0f;
        npc->velocity.x += vx * 0.04f;
        npc->velocity.y += vy * 0.04f;
        if (fabsf(npc->velocity.y) > 2.0f)
            npc->velocity.y *= 0.95f;
    }

    {
        int rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 target NPC.cs 35960");
    if (!pl->dead
        && vec2_dist(player_center_x(pl), player_center_y(pl),
                     npc_center_x(npc), npc_center_y(npc)) < 250.0f) {
        npc->ai[2] = 1.0f;
        npc->direction = (player_center_x(pl) > npc_center_x(npc)) ? -1 : 1;
        if (npc->velocity.x * (float)npc->direction < 0.0f)
            npc->velocity.x = (float)npc->direction * 2.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int case1_flee(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num12 = 4.5f;
    int32_t num13;
    int32_t num14 = 20;
    int32_t num15;
    int32_t num16 = 8;
    int flag5 = 1;
    int flag6 = 0;
    int32_t i;
    const tr_world_t *w;

    /* NPC.cs 35973-36036. */
    npc->lava_immune = 0;
    npc->no_tile_collide = 0;
    if (npc->collide_x) {
        npc->direction *= -1;
        npc->velocity.x = (float)npc->direction * 2.0f;
    }
    if (npc->collide_y)
        npc->velocity.y = (npc->old_velocity.y > 0.0f) ? 1.0f : -1.0f;

    if (math_sign_f32(npc->velocity.x) != npc->direction
        || fabsf(npc->velocity.x) < num12) {
        npc->velocity.x += (float)npc->direction * 0.04f;
        if (npc->velocity.x * (float)npc->direction < 0.0f) {
            if (fabsf(npc->velocity.x) > num12)
                npc->velocity.x += (float)npc->direction * 0.4f;
            else
                npc->velocity.x += (float)npc->direction * 0.2f;
        } else if (fabsf(npc->velocity.x) > num12) {
            npc->velocity.x = (float)npc->direction * num12;
        }
    }

    num13 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f);
    if (npc->direction < 0)
        num13 -= num14;
    num15 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    w = &sim->ck->world;
    for (i = num13; i <= num13 + num14; i++) {
        int32_t j;
        for (j = num15; j < num15 + num16; j++) {
            int sol = 0;
            if (!tile_in(w, i, j))
                continue;
            if (tile_nactive(w, i, j)) {
                sol = main_tile_solid(sim, (int32_t)tile_type_at(w, i, j));
                if (sol < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented tileSolid OOB NPC.cs 36012");
            }
            if (sol || tile_liquid(w, i, j) > 0) {
                if (j < num15 + 5)
                    flag6 = 1;
                flag5 = 0;
                break;
            }
        }
    }

    if (flag5)
        npc->velocity.y += 0.05f;
    else
        npc->velocity.y -= 0.2f;
    if (flag6)
        npc->velocity.y -= 0.3f;
    if (npc->velocity.y > 3.0f)
        npc->velocity.y = 3.0f;
    if (npc->velocity.y < -5.0f)
        npc->velocity.y = -5.0f;
    return TR_TICK_OK;
}

static int fairy_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num17 = 4;
    float dust_x;
    float dust_y;
    int rc;

    /* NPC.cs 36354-36377. Color picks are presentation. Lighting.AddLight
     * is presentation. NextFloat is an argument to NewDustDirect and always
     * runs when timeForVisualEffects is even. Dust.cs 145-165 culls the
     * spawn before further RNG. */
    if (tr_f64_to_i32(sim->world.time_for_visual_effects) % 2 != 0)
        return TR_TICK_OK;
    {
        /* Color.Lerp(value3, value4, NextFloat()). FNA Color.cs 1716. */
        static const uint8_t pal[3][2][4] = {
            { { 255, 105, 180, 255 }, { 255, 182, 193, 255 } }, /* HotPink, LightPink */
            { { 50, 205, 50, 255 }, { 32, 178, 170, 255 } },    /* LimeGreen, LightSeaGreen */
            { { 65, 105, 225, 255 }, { 173, 216, 230, 255 } }   /* RoyalBlue, LightBlue */
        };
        int pi = npc->type == 584 ? 1 : npc->type == 585 ? 2 : 0;
        float t = rng_next_float(sim, 36369u);
        uint8_t c[4];
        int32_t ds = 6000;
        int k;

        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        for (k = 0; k < 4; k++) {
            float a = (float)pal[pi][0][k], b = (float)pal[pi][1][k];

            c[k] = (uint8_t)(int32_t)(a + (b - a) * t);
        }
        dust_x = npc_center_x(npc) + npc->net_offset.x - (float)num17 * 0.5f;
        dust_y = npc_center_y(npc) + npc->net_offset.y - (float)num17 * 0.5f;
        rc = tr_npc_dust_new(sim, dust_x, dust_y, num17 + 4, num17 + 4, 278, 0.0f,
                             0.0f, 200, c[0], c[1], c[2], c[3], 0.65f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, npc->velocity.x * 0.3f,
                                          npc->velocity.y * 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        return rc;
    }
}

int tr_npc_ai_style_112(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t mode;
    int flag = 0;
    int32_t k;
    int32_t n;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_112 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_112 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style112_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=112 NPC.cs 35917",
                                (int)type);

    /* NPC.cs 35919-35933. */
    npc->lava_immune = 1;
    if (sim->world.net_mode != 1 && npc->ai[2] > 1.0f) {
        npc->local_ai[1] += 1.0f;
        if (npc->local_ai[1] >= 18000.0f) {
            npc->ai[2] = 7.0f;
            {
                tr_tick_player_t *pl = player_at(sim, npc->target);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_112 despawn target NPC.cs 35927");
                if (player_center_x(pl) < npc_center_x(npc))
                    npc->direction = 1;
                else
                    npc->direction = -1;
            }
            npc->net_update = 1;
        }
    }

    mode = tr_f32_to_i32(npc->ai[2]);
    switch (mode) {
    case 0:
        rc = case0_hover(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 1:
        rc = case1_flee(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 2:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 lead NPC.cs 36038");
    case 3:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 treasure circle NPC.cs 36108");
    case 4:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 treasure approach NPC.cs 36184");
    case 5:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 treasure despawn NPC.cs 36281");
    case 6:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 wait NPC.cs 36147");
    case 7:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 EncourageDespawn NPC.cs 36329");
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_112 ai[2]=%d NPC.cs 35935",
                                (int)mode);
    }

    /* NPC.cs 36339. */
    npc->dont_take_damage = (npc->ai[2] > 1.0f) ? 1u : 0u;
    npc->dont_take_damage_from_hostiles = npc->dont_take_damage;

    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (k = 0; k < 200; k++) {
        tr_tick_npc_t *other;
        if (k == npc->who_am_i)
            continue;
        if (k >= n)
            continue;
        other = &sim->npcs[k];
        if (!other->active || other->ai_style != 112)
            continue;
        if (fabsf(npc->position.x - other->position.x)
            + fabsf(npc->position.y - other->position.y)
            < (float)npc->width * 1.5f) {
            if (npc->position.y < other->position.y)
                npc->velocity.y -= 0.05f;
            else
                npc->velocity.y += 0.05f;
        }
    }

    if (!flag) {
        npc->direction = (npc->velocity.x >= 0.0f) ? 1 : -1;
        npc->sprite_direction = -npc->direction;
    }

    rc = fairy_dust(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    /* Lighting.AddLight is presentation. NPC.cs 36377.
     * AchievementsHelper.HandleSpecialEvent is presentation; on dedicated
     * server myPlayer != whoAmI so it returns. NPC.cs 36378-36381. */
    return TR_TICK_OK;
}

int tr_npc_find_frame_style112(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame fairy types 583-585. NPC.cs 53066-53076. */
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
    if (!tr_npc_style112_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-112 type NPC.cs 53066");
    }
    npc->rotation = npc->velocity.x * 0.1f;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
