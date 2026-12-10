/* Exact port of the inline aiStyle 59 body (Pumpking scythe).
 * Oracle: NPC.cs 23858-23999. Census ai_styles.json style=59 type 328.
 * Parent is Main.npc[(int)ai[1]]; missing Pumpking takes the orphan arm
 * (NPC.cs 23861-23868). VanillaHitEffect has no type-328 body.
 * NewProjectile type 329 (NPC.cs 23882) stays fail-closed until a fixture
 * reaches parent.ai[3]==2. Dust/gore/sound are presentation. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style59_types[] = {
    328
};

int tr_npc_style59_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style59_types) / sizeof(k_style59_types[0]); i++) {
        if (k_style59_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count || i >= TR_TICK_CS_MAX_NPCS)
        return NULL;
    return &sim->npcs[i];
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center.X. Entity.cs 75-77. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

int tr_npc_ai_style_059(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t pi;
    int32_t ti;
    tr_tick_npc_t *parent;
    tr_tick_player_t *pl;
    float vector121_x;
    float vector121_y;
    float num929;
    float num930;
    float num931;
    float num932;
    float num933;
    float vector122_x;
    float vector122_y;
    float num934;
    float num935;
    float num936;
    float num937;
    float vector123_x;
    float vector123_y;
    float num938;
    float num939;
    float num940;
    float num941;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_059 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_059 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style59_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=59 NPC.cs 23858",
                                (int)type);

    pi = tr_f32_to_i32(npc->ai[1]);
    parent = npc_at(sim, pi);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_059 parent index %d NPC.cs 23861", (int)pi);

    /* NPC.cs 23860. */
    npc->sprite_direction = -tr_f32_to_i32(npc->ai[0]);

    /* NPC.cs 23861-23868. netMode 0 is never 2, so a missing Pumpking dies. */
    if (!parent->active || parent->ai_style != 58) {
        npc->ai[2] += 10.0f;
        if (npc->ai[2] > 50.0f || sim->world.net_mode != 2) {
            npc->life = -1;
            /* VanillaHitEffect has no type-328 body. NPC.cs 66064-73289. */
            npc->active = 0;
        }
    }

    /* NPC.cs 23870-23884. */
    if (sim->world.net_mode != 1 && parent->ai[3] == 2.0f) {
        npc->local_ai[1] += 1.0f;
        if (npc->local_ai[1] > 90.0f) {
            /* Flaming scythe. NPC.cs 23873-23882. */
            const tr_tick_player_t *tp = (npc->target >= 0 && npc->target < TR_TICK_SIM_PLAYER_CAP)
                ? &sim->players[npc->target] : NULL;
            float v0x = npc->position.x + (float)npc->width * 0.5f;
            float v0y = npc->position.y + (float)npc->height * 0.5f + 30.0f;
            float a, b, d;
            int32_t ps = 1000;
            int prc;

            if (!tp)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_059 target NPC.cs 23876");
            npc->local_ai[1] = 0.0f;
            a = tp->position.x + (float)tp->width * 0.5f - v0x;
            b = tp->position.y - v0y;
            d = (float)sqrt((double)(a * a + b * b));
            d = 0.01f / d;
            a *= d;
            b *= d;
            prc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                    npc->position.y + (float)(npc->height / 2), a, b, 329, 60,
                                    0.0f, sim->world.my_player, npc->rotation,
                                    (float)npc->sprite_direction, 0.0f, &ps);
            if (prc == TR_TICK_OK)
                prc = tr_npc_projectile_from_npc(sim, npc, ps);
            if (prc != TR_TICK_OK)
                return prc;
        }
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_059 missing player target=%d NPC.cs 23876",
                                (int)ti);

    if (sim->world.day_time) {
        /* NPC.cs 23886-23889. */
        npc->velocity.y += 0.3f;
        npc->velocity.x *= 0.9f;
    } else if (npc->ai[2] == 0.0f || npc->ai[2] == 3.0f) {
        /* NPC.cs 23890-23937. */
        if (parent->ai[1] == 3.0f)
            encourage_despawn(npc, 10);

        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 180.0f) {
            npc->ai[2] += 1.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }

        vector121_x = npc->position.x + (float)npc->width * 0.5f;
        vector121_y = npc->position.y + (float)npc->height * 0.5f;
        num929 = (entity_center_x(pl->position.x, pl->width)
                  + entity_center_x(parent->position.x, parent->width)) / 2.0f;
        num930 = (entity_center_y(pl->position.y, pl->height)
                  + entity_center_y(parent->position.y, parent->height)) / 2.0f;
        num929 += -170.0f * npc->ai[0] - vector121_x;
        num930 += 90.0f - vector121_y;
        num931 = fabsf(entity_center_x(pl->position.x, pl->width)
                       - entity_center_x(parent->position.x, parent->width))
            + fabsf(entity_center_y(pl->position.y, pl->height)
                    - entity_center_y(parent->position.y, parent->height));
        if (num931 > 700.0f) {
            num929 = entity_center_x(parent->position.x, parent->width)
                - 170.0f * npc->ai[0] - vector121_x;
            num930 = entity_center_y(parent->position.y, parent->height)
                + 90.0f - vector121_y;
        }

        num932 = (float)sqrt((double)(num929 * num929 + num930 * num930));
        num933 = 6.0f;
        if (num932 > 1000.0f)
            num933 = 21.0f;
        else if (num932 > 800.0f)
            num933 = 18.0f;
        else if (num932 > 600.0f)
            num933 = 15.0f;
        else if (num932 > 400.0f)
            num933 = 12.0f;
        else if (num932 > 200.0f)
            num933 = 9.0f;

        if (npc->ai[0] < 0.0f
            && entity_center_x(npc->position.x, npc->width)
                > entity_center_x(parent->position.x, parent->width))
            num929 -= 4.0f;

        if (npc->ai[0] > 0.0f
            && entity_center_x(npc->position.x, npc->width)
                < entity_center_x(parent->position.x, parent->width))
            num929 += 4.0f;

        num932 = num933 / num932;
        npc->velocity.x = (npc->velocity.x * 14.0f + num929 * num932) / 15.0f;
        npc->velocity.y = (npc->velocity.y * 14.0f + num930 * num932) / 15.0f;
        num932 = (float)sqrt((double)(num929 * num929 + num930 * num930));
        if (num932 > 20.0f)
            npc->rotation = (float)atan2((double)num930, (double)num929) + 1.57f;
    } else if (npc->ai[2] == 1.0f) {
        /* NPC.cs 23938-23960. */
        vector122_x = npc->position.x + (float)npc->width * 0.5f;
        vector122_y = npc->position.y + (float)npc->height * 0.5f;
        num934 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector122_x;
        num935 = parent->position.y + 230.0f - vector122_y;
        num936 = (float)sqrt((double)(num934 * num934 + num935 * num935));
        npc->rotation = (float)atan2((double)num935, (double)num934) + 1.57f;
        npc->velocity.x *= 0.95f;
        npc->velocity.y -= 0.3f;
        if (npc->velocity.y < -14.0f)
            npc->velocity.y = -14.0f;

        if (npc->position.y < parent->position.y - 200.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_059 missing player after TargetClosest NPC.cs 23950");
            npc->ai[2] = 2.0f;
            vector122_x = npc->position.x + (float)npc->width * 0.5f;
            vector122_y = npc->position.y + (float)npc->height * 0.5f;
            num934 = pl->position.x + (float)(pl->width / 2) - vector122_x;
            num935 = pl->position.y + (float)(pl->height / 2) - vector122_y;
            num936 = (float)sqrt((double)(num934 * num934 + num935 * num935));
            num936 = 18.0f / num936;
            npc->velocity.x = num934 * num936;
            npc->velocity.y = num935 * num936;
            npc->net_update = 1;
        }
        (void)num936;
    } else if (npc->ai[2] == 2.0f) {
        /* NPC.cs 23962-23966. */
        num937 = fabsf(entity_center_x(npc->position.x, npc->width)
                       - entity_center_x(parent->position.x, parent->width))
            + fabsf(entity_center_y(npc->position.y, npc->height)
                    - entity_center_y(parent->position.y, parent->height));
        if (npc->position.y > pl->position.y || npc->velocity.y < 0.0f
            || num937 > 800.0f)
            npc->ai[2] = 3.0f;
    } else if (npc->ai[2] == 4.0f) {
        /* NPC.cs 23967-23992. */
        vector123_x = npc->position.x + (float)npc->width * 0.5f;
        vector123_y = npc->position.y + (float)npc->height * 0.5f;
        num938 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector123_x;
        num939 = parent->position.y + 230.0f - vector123_y;
        num940 = (float)sqrt((double)(num938 * num938 + num939 * num939));
        npc->rotation = (float)atan2((double)num939, (double)num938) + 1.57f;
        npc->velocity.y *= 0.95f;
        npc->velocity.x += 0.3f * (0.0f - npc->ai[0]);
        if (npc->velocity.x < -14.0f)
            npc->velocity.x = -14.0f;
        if (npc->velocity.x > 14.0f)
            npc->velocity.x = 14.0f;

        if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2) - 500.0f
            || npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2) + 500.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_059 missing player after TargetClosest NPC.cs 23982");
            npc->ai[2] = 5.0f;
            vector123_x = npc->position.x + (float)npc->width * 0.5f;
            vector123_y = npc->position.y + (float)npc->height * 0.5f;
            num938 = pl->position.x + (float)(pl->width / 2) - vector123_x;
            num939 = pl->position.y + (float)(pl->height / 2) - vector123_y;
            num940 = (float)sqrt((double)(num938 * num938 + num939 * num939));
            num940 = 17.0f / num940;
            npc->velocity.x = num938 * num940;
            npc->velocity.y = num939 * num940;
            npc->net_update = 1;
        }
        (void)num940;
    } else if (npc->ai[2] == 5.0f) {
        /* NPC.cs 23994-23998. */
        num941 = fabsf(entity_center_x(npc->position.x, npc->width)
                       - entity_center_x(parent->position.x, parent->width))
            + fabsf(entity_center_y(npc->position.y, npc->height)
                    - entity_center_y(parent->position.y, parent->height));
        if ((npc->velocity.x > 0.0f
             && npc->position.x + (float)(npc->width / 2)
                 > pl->position.x + (float)(pl->width / 2))
            || (npc->velocity.x < 0.0f
                && npc->position.x + (float)(npc->width / 2)
                    < pl->position.x + (float)(pl->width / 2))
            || num941 > 800.0f)
            npc->ai[2] = 0.0f;
    }

    return TR_TICK_OK;
}

int tr_npc_find_frame_style59(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame has no type-328 case, so the switch is a no-op
     * besides position -= netOffset. NPC.cs 50557 / 58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style59_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-59 type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
